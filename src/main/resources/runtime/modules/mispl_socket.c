/*
 * TONDEUR, Hervé, copyleft (c) 2027
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/* ============================================================================
 * mispl_socket.c — Module socket natif MISPL (TCP/UDP, DNS, serveur séquentiel)
 *
 * Ce module utilise uniquement l'ABI publique décrite dans mispl_sdk.h.
 * Il est compilé et lié automatiquement avec le runtime MISPL.
 *
 * API MISPL :
 *   SocketResolve(host) -> [ "127.0.0.1", ... ]
 *   SocketConnect(host, port [, timeoutSeconds]) -> handle
 *   SocketListen(host, port [, backlog]) -> handle
 *   SocketAccept(listenHandle [, timeoutSeconds]) -> clientHandle
 *   SocketUdp() -> handle
 *   SocketSend(handle, texteOuBytes) -> octets envoyés
 *   SocketSendTo(udpHandle, host, port, texteOuBytes) -> octets envoyés
 *   SocketRecv(handle [, maxOctets [, timeoutSeconds]]) -> BINARY
 *   SocketRecvText(handle [, maxOctets [, timeoutSeconds]]) -> STRING
 *   SocketRecvFrom(udpHandle [, maxOctets [, timeoutSeconds]])
 *       -> {"Data": BINARY, "Host": STRING, "Port": INT}
 *   SocketSetTimeout(handle, seconds) -> TRUE
 *   SocketClose(handle) -> TRUE
 *   SocketLastError() -> STRING
 * ==========================================================================*/

#ifndef _WIN32
#  define _POSIX_C_SOURCE 200809L
#  define _DEFAULT_SOURCE
#endif

#include "mispl_sdk.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
typedef int socket_t;
#  define SOCKET_INVALID (-1)
#  define SOCKET_CLOSE close
typedef struct pollfd socket_pollfd;
#else
#  include <winsock2.h>
#  include <ws2tcpip.h>
typedef SOCKET socket_t;
#  define SOCKET_INVALID INVALID_SOCKET
#  define SOCKET_CLOSE closesocket
typedef WSAPOLLFD socket_pollfd;
#endif

#define MISPL_SOCKET_MAX_HANDLES 256
#define MISPL_SOCKET_DEFAULT_RECV 4096

enum SocketHandleKind {
    SOCKET_KIND_CLIENT = 1,
    SOCKET_KIND_LISTEN = 2,
    SOCKET_KIND_UDP = 3
};

typedef struct {
    int used;
    socket_t fd;
    int kind;
    int port;
    char host[128];
} SocketHandle;

static _Thread_local SocketHandle g_socket_handles[MISPL_SOCKET_MAX_HANDLES];
static _Thread_local char g_socket_last_error[256];

/* -------------------------------------------------------------------------- */
/* Erreurs et plateforme                                                       */
/* -------------------------------------------------------------------------- */

static void socket_set_error(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(g_socket_last_error, sizeof(g_socket_last_error), format, args);
    va_end(args);
}

static void socket_set_os_error(const char* action) {
#ifndef _WIN32
    socket_set_error("%s: %s", action, strerror(errno));
#else
    socket_set_error("%s: erreur socket Windows %d", action, (int)WSAGetLastError());
#endif
}

static void socket_platform_init(void) {
#ifdef _WIN32
    static int started = 0;
    if (!started) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) == 0) started = 1;
    }
#endif
}

static int socket_poll_wait(socket_pollfd* fds, int count, double timeout_seconds) {
    int timeout_ms;
    if (timeout_seconds < 0) {
        timeout_ms = -1;
    } else {
        timeout_ms = (int)(timeout_seconds * 1000.0);
        if (timeout_ms < 0) timeout_ms = 0;
    }
#ifndef _WIN32
    int rc = poll(fds, (nfds_t)count, timeout_ms);
#else
    int rc = WSAPoll(fds, (ULONG)count, timeout_ms);
#endif
    if (rc < 0) {
        socket_set_os_error("poll");
        return -1;
    }
    if (rc == 0) {
        socket_set_error("operation socket trop longue (timeout)");
        return 0;
    }
    return 1;
}

static int socket_set_blocking(socket_t fd, int blocking) {
#ifndef _WIN32
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        socket_set_os_error("fcntl(F_GETFL)");
        return -1;
    }
    if (blocking) flags &= ~O_NONBLOCK;
    else flags |= O_NONBLOCK;
    if (fcntl(fd, F_SETFL, flags) < 0) {
        socket_set_os_error("fcntl(F_SETFL)");
        return -1;
    }
    return 0;
#else
    u_long mode = blocking ? 0u : 1u;
    if (ioctlsocket(fd, FIONBIO, &mode) != 0) {
        socket_set_os_error("ioctlsocket(FIONBIO)");
        return -1;
    }
    return 0;
#endif
}

static void socket_set_io_timeouts(socket_t fd, double timeout_seconds) {
    if (timeout_seconds < 0) return;
    if (timeout_seconds > 0 && timeout_seconds < 0.001) timeout_seconds = 0.001;
#ifndef _WIN32
    struct timeval tv;
    long ms = (long)(timeout_seconds * 1000.0);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, (socklen_t)sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, (socklen_t)sizeof(tv));
#else
    DWORD ms = (DWORD)(timeout_seconds * 1000.0);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, (int)sizeof(ms));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, (int)sizeof(ms));
#endif
}

/* -------------------------------------------------------------------------- */
/* Arguments et tableau de handles                                             */
/* -------------------------------------------------------------------------- */

static const char* string_arg(MisplValue** argv, int index, const char* fallback) {
    MisplValue* value = argv[index];
    if (!value || mispl_value_type(value) == MISPL_VALUE_UNKNOWN) return fallback;
    const char* text = mispl_value_get_string(value);
    return text ? text : fallback;
}

static int port_arg(MisplValue* value) {
    int64_t port = 0;
    if (!mispl_value_to_int(value, &port) || port < 0 || port > 65535) return -1;
    return (int)port;
}

static int handle_id_arg(MisplValue* value) {
    int64_t id = 0;
    if (!mispl_value_to_int(value, &id) || id <= 0 || id > MISPL_SOCKET_MAX_HANDLES) return -1;
    return (int)id;
}

static double timeout_arg(int argc, MisplValue** argv, int index, double fallback) {
    if (argc <= index || !argv[index] ||
        mispl_value_type(argv[index]) == MISPL_VALUE_UNKNOWN) {
        return fallback;
    }
    int64_t as_int = 0;
    if (mispl_value_to_int(argv[index], &as_int)) return (double)as_int;
    double as_double = 0.0;
    if (mispl_value_to_double(argv[index], &as_double)) return as_double;
    return fallback;
}

static int handle_alloc(socket_t fd, int kind, const char* host, int port) {
    for (int i = 0; i < MISPL_SOCKET_MAX_HANDLES; i++) {
        if (!g_socket_handles[i].used) {
            SocketHandle* handle = &g_socket_handles[i];
            memset(handle, 0, sizeof(*handle));
            handle->used = 1;
            handle->fd = fd;
            handle->kind = kind;
            handle->port = port;
            if (host) {
                snprintf(handle->host, sizeof(handle->host), "%s", host);
            }
            return i + 1;
        }
    }
    return -1;
}

static SocketHandle* handle_get(int handle_id, int required_kind) {
    if (handle_id <= 0 || handle_id > MISPL_SOCKET_MAX_HANDLES) {
        socket_set_error("identifiant de socket invalide: %d", handle_id);
        return NULL;
    }
    SocketHandle* handle = &g_socket_handles[handle_id - 1];
    if (!handle->used || handle->fd == SOCKET_INVALID) {
        socket_set_error("socket fermee ou invalide: %d", handle_id);
        return NULL;
    }
    if (required_kind != 0 && handle->kind != required_kind) {
        socket_set_error("type de socket incorrect pour l'operation (handle %d)", handle_id);
        return NULL;
    }
    return handle;
}

static int value_bytes(MisplValue* value, const unsigned char** data, size_t* length) {
    if (!value) return 0;
    int type = mispl_value_type(value);
    if (type == MISPL_VALUE_STRING) {
        const char* text = mispl_value_get_string(value);
        *data = (const unsigned char*)(text ? text : "");
        *length = strlen(text ? text : "");
        return 1;
    }
    if (type == MISPL_VALUE_BINARY) {
        *data = (const unsigned char*)mispl_bytes_data(value);
        *length = mispl_bytes_length(value);
        if (!*data && *length != 0) return 0;
        return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* DNS                                                                         */
/* -------------------------------------------------------------------------- */

static MisplValue* socket_resolve_impl(const char* host, int socket_type) {
    struct addrinfo hints;
    struct addrinfo* results = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = socket_type;

    int rc = getaddrinfo(host, NULL, &hints, &results);
    if (rc != 0) {
#ifndef _WIN32
        socket_set_error("resolution DNS de '%s': %s", host, gai_strerror(rc));
#else
        socket_set_error("resolution DNS de '%s': code %d", host, rc);
#endif
        return NULL;
    }

    MisplValue* array = mispl_make_array(0, NULL);
    char ip[INET6_ADDRSTRLEN];
    for (struct addrinfo* current = results; current; current = current->ai_next) {
        void* address = NULL;
        if (current->ai_family == AF_INET) {
            address = &((struct sockaddr_in*)current->ai_addr)->sin_addr;
        } else if (current->ai_family == AF_INET6) {
            address = &((struct sockaddr_in6*)current->ai_addr)->sin6_addr;
        } else {
            continue;
        }
        if (inet_ntop(current->ai_family, address, ip, sizeof(ip))) {
            mispl_array_push(array, mispl_str(ip));
        }
    }
    freeaddrinfo(results);
    return array;
}

static MisplValue* fn_socket_resolve(int32_t argc, MisplValue** argv) {
    socket_platform_init();
    if (argc < 1) {
        socket_set_error("SocketResolve(host) requiert un hote");
        return mispl_unknown();
    }
    const char* host = string_arg(argv, 0, NULL);
    if (!host || !host[0]) {
        socket_set_error("SocketResolve: hote vide");
        return mispl_unknown();
    }
    MisplValue* result = socket_resolve_impl(host, SOCK_STREAM);
    return result ? result : mispl_unknown();
}

/* -------------------------------------------------------------------------- */
/* TCP client                                                                  */
/* -------------------------------------------------------------------------- */

static int wait_connect(socket_t fd, double timeout_seconds) {
    socket_pollfd pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.fd = fd;
    pfd.events = POLLOUT;
    int wait_rc = socket_poll_wait(&pfd, 1, timeout_seconds);
    if (wait_rc <= 0) return -1;

    int socket_error = 0;
    socklen_t error_length = (socklen_t)sizeof(socket_error);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, (char*)&socket_error, &error_length) < 0) {
        socket_set_os_error("getsockopt(SO_ERROR)");
        return -1;
    }
    if (socket_error != 0) {
#ifndef _WIN32
        socket_set_error("connexion refusee ou impossible: %s", strerror(socket_error));
#else
        socket_set_error("connexion impossible: erreur socket %d", socket_error);
#endif
        return -1;
    }
    return 0;
}

static socket_t tcp_connect(const char* host, int port, double timeout_seconds) {
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);

    struct addrinfo hints;
    struct addrinfo* results = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port_text, &hints, &results) != 0) {
        socket_set_error("resolution/connexion de %s:%d impossible", host, port);
        return SOCKET_INVALID;
    }

    socket_t fd = SOCKET_INVALID;
    for (struct addrinfo* current = results; current; current = current->ai_next) {
        fd = socket(current->ai_family, current->ai_socktype, current->ai_protocol);
        if (fd == SOCKET_INVALID) continue;

        if (timeout_seconds >= 0 && socket_set_blocking(fd, 0) != 0) {
            SOCKET_CLOSE(fd);
            fd = SOCKET_INVALID;
            continue;
        }

        int connect_rc = connect(fd, current->ai_addr, (socklen_t)current->ai_addrlen);
        int connected = 0;
        if (connect_rc == 0) {
            connected = 1;
        } else if (timeout_seconds >= 0) {
#ifndef _WIN32
            int would_block = (errno == EINPROGRESS);
#else
            int would_block = (WSAGetLastError() == WSAEWOULDBLOCK);
#endif
            if (would_block && wait_connect(fd, timeout_seconds) == 0) {
                connected = 1;
            }
        }

        if (connected) {
            if (timeout_seconds >= 0) socket_set_blocking(fd, 1);
            socket_set_io_timeouts(fd, timeout_seconds);
            break;
        }

        SOCKET_CLOSE(fd);
        fd = SOCKET_INVALID;
    }

    freeaddrinfo(results);
    if (fd == SOCKET_INVALID && g_socket_last_error[0] == '\0') {
        socket_set_error("connexion a %s:%d impossible", host, port);
    }
    return fd;
}

static MisplValue* fn_socket_connect(int32_t argc, MisplValue** argv) {
    socket_platform_init();
    if (argc < 2) {
        socket_set_error("SocketConnect(host, port [, timeout]) requiert host et port");
        return mispl_unknown();
    }
    const char* host = string_arg(argv, 0, NULL);
    int port = port_arg(argv[1]);
    double timeout = timeout_arg(argc, argv, 2, 30.0);
    if (!host || !host[0] || port < 0) {
        socket_set_error("SocketConnect: hote ou port invalide");
        return mispl_unknown();
    }

    socket_t fd = tcp_connect(host, port, timeout);
    if (fd == SOCKET_INVALID) return mispl_unknown();

    int handle = handle_alloc(fd, SOCKET_KIND_CLIENT, host, port);
    if (handle <= 0) {
        SOCKET_CLOSE(fd);
        socket_set_error("nombre maximal de sockets atteint");
        return mispl_unknown();
    }
    g_socket_last_error[0] = '\0';
    return mispl_int((int64_t)handle);
}

/* -------------------------------------------------------------------------- */
/* TCP serveur                                                                 */
/* -------------------------------------------------------------------------- */

static MisplValue* fn_socket_listen(int32_t argc, MisplValue** argv) {
    socket_platform_init();
    if (argc < 2) {
        socket_set_error("SocketListen(host, port [, backlog]) requiert host et port");
        return mispl_unknown();
    }
    const char* host = string_arg(argv, 0, "127.0.0.1");
    int port = port_arg(argv[1]);
    int backlog = (int)timeout_arg(argc, argv, 2, 16.0);
    if (port < 0 || backlog <= 0) {
        socket_set_error("SocketListen: port ou backlog invalide");
        return mispl_unknown();
    }

    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    struct addrinfo* results = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    if (getaddrinfo(host, port_text, &hints, &results) != 0) {
        socket_set_error("SocketListen: resolution de %s:%d impossible", host, port);
        return mispl_unknown();
    }

    socket_t fd = SOCKET_INVALID;
    for (struct addrinfo* current = results; current; current = current->ai_next) {
        fd = socket(current->ai_family, current->ai_socktype, current->ai_protocol);
        if (fd == SOCKET_INVALID) continue;
        int reuse = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, (socklen_t)sizeof(reuse));
        if (bind(fd, current->ai_addr, (socklen_t)current->ai_addrlen) == 0 &&
            listen(fd, backlog) == 0) {
            break;
        }
        socket_set_os_error("bind/listen");
        SOCKET_CLOSE(fd);
        fd = SOCKET_INVALID;
    }
    freeaddrinfo(results);

    if (fd == SOCKET_INVALID) return mispl_unknown();
    int handle = handle_alloc(fd, SOCKET_KIND_LISTEN, host, port);
    if (handle <= 0) {
        SOCKET_CLOSE(fd);
        socket_set_error("nombre maximal de sockets atteint");
        return mispl_unknown();
    }
    g_socket_last_error[0] = '\0';
    return mispl_int((int64_t)handle);
}

static MisplValue* fn_socket_accept(int32_t argc, MisplValue** argv) {
    double timeout = timeout_arg(argc, argv, 1, -1.0);
    int listen_id = argc > 0 ? handle_id_arg(argv[0]) : -1;
    SocketHandle* listener = handle_get(listen_id, SOCKET_KIND_LISTEN);
    if (!listener) return mispl_unknown();

    if (timeout >= 0) {
        socket_pollfd pfd;
        memset(&pfd, 0, sizeof(pfd));
        pfd.fd = listener->fd;
        pfd.events = POLLIN;
        if (socket_poll_wait(&pfd, 1, timeout) <= 0) return mispl_unknown();
    }

    struct sockaddr_storage address;
    socklen_t address_length = (socklen_t)sizeof(address);
    socket_t client = accept(listener->fd, (struct sockaddr*)&address, &address_length);
    if (client == SOCKET_INVALID) {
        socket_set_os_error("accept");
        return mispl_unknown();
    }

    char host[NI_MAXHOST];
    char service[NI_MAXSERV];
    host[0] = '\0';
    service[0] = '\0';
    getnameinfo((struct sockaddr*)&address, address_length,
                host, sizeof(host), service, sizeof(service),
                NI_NUMERICHOST | NI_NUMERICSERV);
    int port = atoi(service);
    int handle = handle_alloc(client, SOCKET_KIND_CLIENT, host, port);
    if (handle <= 0) {
        SOCKET_CLOSE(client);
        socket_set_error("nombre maximal de sockets atteint");
        return mispl_unknown();
    }
    g_socket_last_error[0] = '\0';
    return mispl_int((int64_t)handle);
}

/* -------------------------------------------------------------------------- */
/* UDP                                                                         */
/* -------------------------------------------------------------------------- */

static MisplValue* fn_socket_udp(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    socket_platform_init();
    /* IPv4 volontairement : les endpoints IPv6 sont gérés par TCP via DNS.
       Un module UDP IPv6 pourra étendre cette fonction sans changer l'API. */
    socket_t fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == SOCKET_INVALID) {
        socket_set_os_error("socket(UDP)");
        return mispl_unknown();
    }
    int handle = handle_alloc(fd, SOCKET_KIND_UDP, "udp", 0);
    if (handle <= 0) {
        SOCKET_CLOSE(fd);
        socket_set_error("nombre maximal de sockets atteint");
        return mispl_unknown();
    }
    return mispl_int((int64_t)handle);
}

static int resolve_endpoint(const char* host, int port, struct sockaddr_storage* storage,
                            socklen_t* length) {
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    struct addrinfo* results = NULL;
    memset(&hints, 0, sizeof(hints));
    /* Doit correspondre à fn_socket_udp() qui crée un socket AF_INET. */
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, port_text, &hints, &results) != 0 || !results) {
        socket_set_error("resolution UDP de %s:%d impossible", host, port);
        return -1;
    }
    memcpy(storage, results->ai_addr, results->ai_addrlen);
    *length = (socklen_t)results->ai_addrlen;
    freeaddrinfo(results);
    return 0;
}

static MisplValue* fn_socket_send_to(int32_t argc, MisplValue** argv) {
    if (argc < 4) {
        socket_set_error("SocketSendTo(udp, host, port, data) requiert 4 arguments");
        return mispl_unknown();
    }
    SocketHandle* handle = handle_get(handle_id_arg(argv[0]), SOCKET_KIND_UDP);
    if (!handle) return mispl_unknown();
    const char* host = string_arg(argv, 1, NULL);
    int port = port_arg(argv[2]);
    const unsigned char* data = NULL;
    size_t length = 0;
    if (!host || port < 0 || !value_bytes(argv[3], &data, &length)) {
        socket_set_error("SocketSendTo: host, port ou donnees invalides");
        return mispl_unknown();
    }

    struct sockaddr_storage destination;
    socklen_t destination_length = 0;
    if (resolve_endpoint(host, port, &destination, &destination_length) != 0) {
        return mispl_unknown();
    }
#ifndef _WIN32
    ssize_t sent = sendto(handle->fd, data, length, 0,
                          (struct sockaddr*)&destination, destination_length);
#else
    int sent = sendto(handle->fd, (const char*)data, (int)length, 0,
                      (struct sockaddr*)&destination, destination_length);
#endif
    if (sent < 0) {
        socket_set_os_error("sendto");
        return mispl_unknown();
    }
    return mispl_int((int64_t)sent);
}

/* -------------------------------------------------------------------------- */
/* Envoi / reception                                                           */
/* -------------------------------------------------------------------------- */

static MisplValue* fn_socket_send(int32_t argc, MisplValue** argv) {
    if (argc < 2) {
        socket_set_error("SocketSend(handle, data) requiert handle et donnees");
        return mispl_unknown();
    }
    SocketHandle* handle = handle_get(handle_id_arg(argv[0]), SOCKET_KIND_CLIENT);
    if (!handle) return mispl_unknown();
    const unsigned char* data = NULL;
    size_t length = 0;
    if (!value_bytes(argv[1], &data, &length)) {
        socket_set_error("SocketSend: donnees texte ou BINARY requises");
        return mispl_unknown();
    }

    size_t total = 0;
    while (total < length) {
#ifndef _WIN32
        ssize_t sent = send(handle->fd, data + total, length - total, 0);
#else
        int sent = send(handle->fd, (const char*)(data + total), (int)(length - total), 0);
#endif
        if (sent < 0) {
            socket_set_os_error("send");
            return mispl_unknown();
        }
        if (sent == 0) break;
        total += (size_t)sent;
    }
    return mispl_int((int64_t)total);
}

static MisplValue* recv_common(int32_t argc, MisplValue** argv, int as_text, int from_udp) {
    int handle_id = argc > 0 ? handle_id_arg(argv[0]) : -1;
    int required_kind = from_udp ? SOCKET_KIND_UDP : SOCKET_KIND_CLIENT;
    SocketHandle* handle = handle_get(handle_id, required_kind);
    if (!handle) return mispl_unknown();

    int64_t requested = MISPL_SOCKET_DEFAULT_RECV;
    if (argc > 1 && argv[1] && mispl_value_type(argv[1]) != MISPL_VALUE_UNKNOWN) {
        int64_t parsed = 0;
        if (!mispl_value_to_int(argv[1], &parsed) || parsed <= 0) {
            socket_set_error("SocketRecv: taille maximale invalide");
            return mispl_unknown();
        }
        requested = parsed;
    }
    size_t max_length = (size_t)requested;
    double timeout = timeout_arg(argc, argv, 2, -1.0);

    if (socket_poll_wait(&(socket_pollfd){handle->fd, POLLIN, 0}, 1, timeout) <= 0) {
        return mispl_unknown();
    }

    unsigned char* buffer = (unsigned char*)malloc(max_length + 1);
    if (!buffer) {
        socket_set_error("memoire de reception insuffisante");
        return mispl_unknown();
    }

    struct sockaddr_storage source;
    socklen_t source_length = (socklen_t)sizeof(source);
#ifndef _WIN32
    ssize_t received;
    if (from_udp) {
        received = recvfrom(handle->fd, buffer, max_length, 0,
                            (struct sockaddr*)&source, &source_length);
    } else {
        received = recv(handle->fd, buffer, max_length, 0);
    }
#else
    int received;
    if (from_udp) {
        received = recvfrom(handle->fd, (char*)buffer, (int)max_length, 0,
                            (struct sockaddr*)&source, &source_length);
    } else {
        received = recv(handle->fd, (char*)buffer, (int)max_length, 0);
    }
#endif

    if (received < 0) {
        socket_set_os_error(from_udp ? "recvfrom" : "recv");
        free(buffer);
        return mispl_unknown();
    }
    if (received == 0 && !from_udp) {
        socket_set_error("connexion fermee par le correspondant");
        free(buffer);
        return mispl_unknown();
    }

    MisplValue* result;
    if (from_udp) {
        char host[NI_MAXHOST];
        char service[NI_MAXSERV];
        host[0] = '\0';
        service[0] = '\0';
        getnameinfo((struct sockaddr*)&source, source_length,
                    host, sizeof(host), service, sizeof(service),
                    NI_NUMERICHOST | NI_NUMERICSERV);
        MisplValue* data = as_text
            ? mispl_string_new_len((const char*)buffer, (size_t)received)
            : mispl_bytes_new(buffer, (size_t)received);
        MisplValue* entries[6] = {
            mispl_str("Data"), data,
            mispl_str("Host"), mispl_str(host),
            mispl_str("Port"), mispl_int((int64_t)atoi(service))
        };
        result = mispl_make_dict(6, entries);
    } else if (as_text) {
        result = mispl_string_new_len((const char*)buffer, (size_t)received);
    } else {
        result = mispl_bytes_new(buffer, (size_t)received);
    }

    free(buffer);
    return result;
}

static MisplValue* fn_socket_recv(int32_t argc, MisplValue** argv) {
    return recv_common(argc, argv, 0, 0);
}

static MisplValue* fn_socket_recv_text(int32_t argc, MisplValue** argv) {
    return recv_common(argc, argv, 1, 0);
}

static MisplValue* fn_socket_recv_from(int32_t argc, MisplValue** argv) {
    return recv_common(argc, argv, 0, 1);
}

/* -------------------------------------------------------------------------- */
/* Timeout, fermeture et dernière erreur                                       */
/* -------------------------------------------------------------------------- */

static MisplValue* fn_socket_set_timeout(int32_t argc, MisplValue** argv) {
    if (argc < 2) return mispl_bool(0);
    SocketHandle* handle = handle_get(handle_id_arg(argv[0]), 0);
    if (!handle) return mispl_bool(0);
    double seconds = timeout_arg(argc, argv, 1, -1.0);
    socket_set_io_timeouts(handle->fd, seconds);
    return mispl_bool(1);
}

static MisplValue* fn_socket_close(int32_t argc, MisplValue** argv) {
    if (argc < 1) return mispl_bool(0);
    int id = handle_id_arg(argv[0]);
    if (id <= 0) return mispl_bool(0);
    SocketHandle* handle = &g_socket_handles[id - 1];
    if (!handle->used) return mispl_bool(1);
    if (handle->fd != SOCKET_INVALID) SOCKET_CLOSE(handle->fd);
    memset(handle, 0, sizeof(*handle));
    return mispl_bool(1);
}

static MisplValue* fn_socket_last_error(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    return mispl_str(g_socket_last_error);
}

/* -------------------------------------------------------------------------- */
/* Enregistrement                                                              */
/* -------------------------------------------------------------------------- */

void mispl_socket_module_register(void) {
    mispl_register_native("SOCKETRESOLVE", fn_socket_resolve);
    mispl_register_native("SOCKETCONNECT", fn_socket_connect);
    mispl_register_native("SOCKETLISTEN", fn_socket_listen);
    mispl_register_native("SOCKETACCEPT", fn_socket_accept);
    mispl_register_native("SOCKETUDP", fn_socket_udp);
    mispl_register_native("SOCKETSEND", fn_socket_send);
    mispl_register_native("SOCKETSENDTO", fn_socket_send_to);
    mispl_register_native("SOCKETRECV", fn_socket_recv);
    mispl_register_native("SOCKETRECVTEXT", fn_socket_recv_text);
    mispl_register_native("SOCKETRECVFROM", fn_socket_recv_from);
    mispl_register_native("SOCKETSETTIMEOUT", fn_socket_set_timeout);
    mispl_register_native("SOCKETCLOSE", fn_socket_close);
    mispl_register_native("SOCKETLASTERROR", fn_socket_last_error);
}

#ifndef MISPL_SOCKET_NO_CONSTRUCTOR
__attribute__((constructor))
static void mispl_socket_module_constructor(void) {
    mispl_socket_module_register();
}
#endif
