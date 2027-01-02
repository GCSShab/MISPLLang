/**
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
 *
 * @author TONDEUR, Hervé
 */

package fr.mispl.compiler;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledOnOs;
import org.junit.jupiter.api.condition.OS;
import org.junit.jupiter.api.io.TempDir;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Tests d'intégration du module natif de sockets (TCP/UDP, DNS, timeouts,
 * serveur séquentiel).
 */
@EnabledOnOs(OS.LINUX)
class SocketModuleTest {

    @Test
    void resolvesNumericAddress() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                A := SocketResolve("127.0.0.1");
                Message("resolve=" + Len(A) + ":" + A[0]);
                Message("error=[" + SocketLastError() + "]");
                RETURN ?;
                """);
        assertEquals(0, r.exitCode(), r.output());
        assertTrue(r.output().contains("resolve=1:127.0.0.1"), r.output());
        assertTrue(r.output().contains("error=[]"), r.output());
    }

    @Test
    void tcpClientExchangesDataWithExternalServer() throws Exception {
        try (ServerSocket server = new ServerSocket(0, 1, InetAddress.getLoopbackAddress())) {
            int port = server.getLocalPort();
            Thread serverThread = new Thread(() -> {
                try (Socket client = server.accept();
                     BufferedReader in = new BufferedReader(new InputStreamReader(
                             client.getInputStream(), StandardCharsets.UTF_8))) {
                    String line = in.readLine();
                    client.getOutputStream().write(("PONG:" + line + "\n")
                            .getBytes(StandardCharsets.UTF_8));
                } catch (Exception ignored) {
                    // Le test principal vérifie la sortie et l'échange.
                }
            });
            serverThread.start();

            CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                    S := SocketConnect("127.0.0.1", %d, 5);
                    Message("handle=" + (S > 0));
                    N := SocketSend(S, "ping" + Chr(10));
                    Message("sent=" + N);
                    R := SocketRecvText(S, 1024, 5);
                    Message("recv=" + Trim(R));
                    Message("error=[" + SocketLastError() + "]");
                    SocketClose(S);
                    RETURN ?;
                    """.formatted(port));

            serverThread.join(5000);
            String out = r.output();
            assertEquals(0, r.exitCode(), out);
            for (String expected : new String[] {
                    "handle=TRUE",
                    "sent=5",
                    "recv=PONG:ping",
                    "error=[]"
            }) {
                assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
            }
        }
    }

    @Test
    void udpClientExchangesDatagram() throws Exception {
        try (DatagramSocket server = new DatagramSocket(0, InetAddress.getLoopbackAddress())) {
            int port = server.getLocalPort();
            Thread serverThread = new Thread(() -> {
                try {
                    byte[] buffer = new byte[4096];
                    DatagramPacket packet = new DatagramPacket(buffer, buffer.length);
                    server.receive(packet);
                    byte[] reply = "PONG-UDP".getBytes(StandardCharsets.UTF_8);
                    server.send(new DatagramPacket(reply, reply.length,
                            packet.getAddress(), packet.getPort()));
                } catch (Exception ignored) {
                    // Le test principal vérifie l'échange.
                }
            });
            serverThread.start();

            CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                    U := SocketUdp();
                    N := SocketSendTo(U, "127.0.0.1", %d, "ping-udp");
                    Message("sent=" + N);
                    R := SocketRecvFrom(U, 4096, 5);
                    Message("host=" + R.Host);
                    Message("portKnown=" + (R.Port > 0));
                    Message("data=" + BytesText(R.Data));
                    SocketClose(U);
                    RETURN ?;
                    """.formatted(port));

            serverThread.join(5000);
            String out = r.output();
            assertEquals(0, r.exitCode(), out);
            for (String expected : new String[] {
                    "sent=8",
                    "host=127.0.0.1",
                    "portKnown=TRUE",
                    "data=PONG-UDP"
            }) {
                assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
            }
        }
    }

    @Test
    void sequentialTcpServerAcceptsAndReplies(@TempDir Path dir) throws Exception {
        int port = freeLoopbackPort();
        Path source = dir.resolve("server.mispl");
        Files.writeString(source, """
                L := SocketListen("127.0.0.1", %d, 4);
                Message("listen=" + (L > 0));
                C := SocketAccept(L, 10);
                Message("accepted=" + (C > 0));
                Q := SocketRecvText(C, 1024, 5);
                Message("request=" + Trim(Q));
                SocketSend(C, "HELLO" + Chr(10));
                SocketClose(C);
                SocketClose(L);
                RETURN ?;
                """.formatted(port));

        CompilationResult compiled = CompilerTestSupport.compileOnly(
                Files.readString(source), dir);
        Path log = dir.resolve("server-process.log");
        Process process = new ProcessBuilder(compiled.artifact().toString())
                .directory(dir.toFile())
                .redirectErrorStream(true)
                .redirectOutput(log.toFile())
                .start();

        try (Socket client = waitForServer(port, process, log)) {
            client.getOutputStream().write("abc\n".getBytes(StandardCharsets.UTF_8));
            client.getOutputStream().flush();
            BufferedReader reader = new BufferedReader(new InputStreamReader(
                    client.getInputStream(), StandardCharsets.UTF_8));
            assertEquals("HELLO", reader.readLine());
        }

        assertTrue(process.waitFor(30, java.util.concurrent.TimeUnit.SECONDS),
                "Le serveur MISPL devrait se terminer après une connexion");
        String out = Files.readString(log);
        assertEquals(0, process.exitValue(), out);
        assertTrue(out.contains("listen=TRUE"), out);
        assertTrue(out.contains("accepted=TRUE"), out);
        assertTrue(out.contains("request=abc"), out);
    }

    @Test
    void acceptTimeoutReturnsUnknownAndErrorMessage(@TempDir Path dir) throws Exception {
        int port = freeLoopbackPort();
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                L := SocketListen("127.0.0.1", %d, 1);
                C := SocketAccept(L, 1);
                Message("timeout=" + (C = ?));
                Message("error=" + (Len(SocketLastError()) > 0));
                SocketClose(L);
                RETURN ?;
                """.formatted(port));
        assertEquals(0, r.exitCode(), r.output());
        assertTrue(r.output().contains("timeout=TRUE"), r.output());
        assertTrue(r.output().contains("error=TRUE"), r.output());
    }

    @Test
    void invalidNonIntegerHandleAndSizeAreRejectedSafely() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("close=" + SocketClose("pas-un-handle"));
                Message("accept=" + (SocketAccept("pas-un-handle", 0) = ?));
                Message("send=" + (SocketSend("pas-un-handle", "hi") = ?));
                Message("recv=" + (SocketRecv("pas-un-handle", "pas-une-taille") = ?));
                Message("timeout=" + SocketSetTimeout("pas-un-handle", 1));
                U := SocketUdp();
                Message("udpBadSize=" + (SocketRecvFrom(U, "pas-une-taille", 0) = ?));
                Message("udpErr=" + (Len(SocketLastError()) > 0));
                SocketClose(U);
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : new String[] {
                "close=FALSE",
                "accept=TRUE",
                "send=TRUE",
                "recv=TRUE",
                "timeout=FALSE",
                "udpBadSize=TRUE",
                "udpErr=TRUE"
        }) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    private static int freeLoopbackPort() throws Exception {
        try (ServerSocket socket = new ServerSocket(0, 1, InetAddress.getLoopbackAddress())) {
            return socket.getLocalPort();
        }
    }

    private static Socket waitForServer(int port, Process process, Path log) throws Exception {
        long deadline = System.currentTimeMillis() + 20_000;
        Exception last = null;
        while (System.currentTimeMillis() < deadline) {
            if (!process.isAlive()) {
                throw new IllegalStateException("Serveur mort prématurément:\n"
                        + (Files.exists(log) ? Files.readString(log) : ""));
            }
            try {
                return new Socket(InetAddress.getLoopbackAddress(), port);
            } catch (Exception e) {
                last = e;
                Thread.sleep(100);
            }
        }
        throw new IllegalStateException("Serveur injoignable sur le port " + port, last);
    }
}
