#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#define MISPL_MAX_FILES 64
#define MISPL_MAX_TEXT_WIDTH 1000000

/* ============================================================================
 * MISPL dynamic value representation (passed as opaque ptr in LLVM 18 IR)
 * ============================================================================ */

typedef enum {
    MISPL_UNKNOWN = 0,
    MISPL_INT     = 1,
    MISPL_FLOAT   = 2,
    MISPL_BOOL    = 3,
    MISPL_STRING  = 4,
    MISPL_OBJ     = 5,
    MISPL_ARRAY   = 6,
    MISPL_DICT    = 7
} MisplKind;

typedef struct {
    int32_t kind;
    union {
        int64_t i;
        double  f;
        char*   s;
        void*   p;
    } v;
} MisplValue;

typedef struct {
    MisplValue** items;
    size_t len;
    size_t cap;
} MisplArray;

typedef struct {
    char** keys;
    MisplValue** values;
    size_t len;
    size_t cap;
} MisplDict;

/* Entry point emitted by the MISPL -> LLVM IR compiler */
extern MisplValue* mispl_main(void);

/* ============================================================================
 * Simple arena allocator (freed automatically at program exit)
 * ============================================================================ */

typedef struct ArenaNode {
    void* ptr;
    struct ArenaNode* next;
} ArenaNode;

static ArenaNode* g_arena = NULL;

static void* mispl_malloc(size_t n) {
    void* p = malloc(n == 0 ? 1 : n);
    if (!p) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    ArenaNode* node = (ArenaNode*)malloc(sizeof(ArenaNode));
    if (node) {
        node->ptr = p;
        node->next = g_arena;
        g_arena = node;
    }
    return p;
}

static char* mispl_strdup(const char* s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char* copy = (char*)mispl_malloc(len + 1);
    memcpy(copy, s, len + 1);
    return copy;
}

static char* mispl_strndup(const char* s, size_t len) {
    char* copy = (char*)mispl_malloc(len + 1);
    if (len > 0) memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

static FILE* g_open_files[MISPL_MAX_FILES];

static void mispl_runtime_cleanup(void) {
    for (int i = 0; i < MISPL_MAX_FILES; i++) {
        if (g_open_files[i]) {
            fclose(g_open_files[i]);
            g_open_files[i] = NULL;
        }
    }
    ArenaNode* cur = g_arena;
    while (cur) {
        ArenaNode* next = cur->next;
        free(cur->ptr);
        free(cur);
        cur = next;
    }
    g_arena = NULL;
}

/* ============================================================================
 * Dynamic text buffers and last-error reporting
 * ============================================================================ */

typedef struct {
    char* data;
    size_t len;
    size_t cap;
} MisplBuf;

static void mbuf_init(MisplBuf* b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void mbuf_reserve(MisplBuf* b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return;
    size_t cap = b->cap ? b->cap : 64;
    while (cap < b->len + extra + 1) cap *= 2;
    char* p = (char*)realloc(b->data, cap);
    if (!p) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    b->data = p;
    b->cap = cap;
}

static void mbuf_append_n(MisplBuf* b, const char* s, size_t n) {
    if (n == 0) return;
    mbuf_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void mbuf_append(MisplBuf* b, const char* s) {
    if (!s) s = "";
    mbuf_append_n(b, s, strlen(s));
}

static void mbuf_putc(MisplBuf* b, char c) {
    mbuf_append_n(b, &c, 1);
}

static void mbuf_free(MisplBuf* b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static char* mbuf_take(MisplBuf* b) {
    if (!b->data) {
        char* empty = (char*)malloc(1);
        if (!empty) {
            fprintf(stderr, "MISPL runtime: out of memory\n");
            exit(1);
        }
        empty[0] = '\0';
        return empty;
    }
    char* data = b->data;
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    return data;
}

static char g_last_error[512] = "";

static void mispl_clear_last_error(void) {
    g_last_error[0] = '\0';
}

static void mispl_set_last_error(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_last_error, sizeof(g_last_error), fmt, ap);
    va_end(ap);
}

static void mispl_set_errno_error(const char* op, const char* path) {
    mispl_set_last_error("%s '%s': %s", op, path ? path : "", strerror(errno));
}

/* ============================================================================
 * Portable string helpers
 * ============================================================================ */

static int mispl_stricmp(const char* a, const char* b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int mispl_strnicmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (!a[i] || !b[i]) {
            return tolower((unsigned char)a[i]) - tolower((unsigned char)b[i]);
        }
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
    }
    return 0;
}

/* ============================================================================
 * Value constructors
 * ============================================================================ */

static MisplValue g_unknown = { MISPL_UNKNOWN, { .i = 0 } };
static MisplValue g_true    = { MISPL_BOOL,    { .i = 1 } };
static MisplValue g_false   = { MISPL_BOOL,    { .i = 0 } };

MisplValue* mispl_unknown(void) {
    return &g_unknown;
}

MisplValue* mispl_int(int64_t val) {
    MisplValue* r = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    r->kind = MISPL_INT;
    r->v.i = val;
    return r;
}

MisplValue* mispl_float(double val) {
    MisplValue* r = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    r->kind = MISPL_FLOAT;
    r->v.f = val;
    return r;
}

MisplValue* mispl_bool(int32_t val) {
    return val ? &g_true : &g_false;
}

MisplValue* mispl_str(const char* s) {
    MisplValue* r = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    r->kind = MISPL_STRING;
    r->v.s = mispl_strdup(s ? s : "");
    return r;
}

static MisplValue* mbuf_to_value(MisplBuf* b) {
    char* text = mbuf_take(b);
    MisplValue* v = mispl_str(text);
    free(text);
    return v;
}

static MisplValue* mispl_obj(const char* path) {
    MisplValue* r = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    r->kind = MISPL_OBJ;
    r->v.s = mispl_strdup(path ? path : "");
    return r;
}

/* ============================================================================
 * Context store (seeded via --ctx key=value on executable CLI)
 * ============================================================================ */

typedef struct CtxEntry {
    char* key;
    MisplValue* val;
    struct CtxEntry* next;
} CtxEntry;

static CtxEntry* g_ctx = NULL;

static MisplValue* parse_ctx_value(const char* raw) {
    if (!raw || strcmp(raw, "?") == 0) return mispl_unknown();
    if (mispl_stricmp(raw, "true") == 0 || mispl_stricmp(raw, "yes") == 0) return mispl_bool(1);
    if (mispl_stricmp(raw, "false") == 0 || mispl_stricmp(raw, "no") == 0) return mispl_bool(0);

    char* end = NULL;
    long long iv = strtoll(raw, &end, 10);
    if (*raw != '\0' && end && *end == '\0') {
        return mispl_int((int64_t)iv);
    }
    double dv = strtod(raw, &end);
    if (*raw != '\0' && end && *end == '\0') {
        return mispl_float(dv);
    }
    return mispl_str(raw);
}

static void mispl_ctx_set(const char* key, MisplValue* val) {
    for (CtxEntry* e = g_ctx; e; e = e->next) {
        if (mispl_stricmp(e->key, key) == 0) {
            e->val = val;
            return;
        }
    }
    CtxEntry* e = (CtxEntry*)mispl_malloc(sizeof(CtxEntry));
    e->key = mispl_strdup(key);
    e->val = val;
    e->next = g_ctx;
    g_ctx = e;
}

static MisplValue* mispl_ctx_get(const char* key) {
    for (CtxEntry* e = g_ctx; e; e = e->next) {
        if (mispl_stricmp(e->key, key) == 0) {
            return e->val;
        }
    }
    return NULL;
}

static int mispl_ctx_has_prefix(const char* prefix) {
    size_t len = strlen(prefix);
    for (CtxEntry* e = g_ctx; e; e = e->next) {
        if (mispl_strnicmp(e->key, prefix, len) == 0 && e->key[len] == '.') {
            return 1;
        }
    }
    return 0;
}

/* ============================================================================
 * Conversion helpers
 * ============================================================================ */

static void append_value_repr(MisplBuf* b, MisplValue* v, int depth);

static const char* val_to_cstr(MisplValue* v) {
    if (!v || v->kind == MISPL_UNKNOWN) return "";
    if (v->kind == MISPL_STRING || v->kind == MISPL_OBJ) return v->v.s ? v->v.s : "";
    if (v->kind == MISPL_BOOL) return v->v.i ? "TRUE" : "FALSE";
    char buf[128];
    if (v->kind == MISPL_INT) {
        snprintf(buf, sizeof(buf), "%lld", (long long)v->v.i);
        return mispl_strdup(buf);
    }
    if (v->kind == MISPL_FLOAT) {
        snprintf(buf, sizeof(buf), "%.15g", v->v.f);
        return mispl_strdup(buf);
    }
    if (v->kind == MISPL_ARRAY || v->kind == MISPL_DICT) {
        MisplBuf b;
        mbuf_init(&b);
        append_value_repr(&b, v, 0);
        char* text = mbuf_take(&b);
        const char* result = mispl_strdup(text);
        free(text);
        return result;
    }
    return "";
}

static MisplArray* as_array(MisplValue* v) {
    return (v && v->kind == MISPL_ARRAY) ? (MisplArray*)v->v.p : NULL;
}

static MisplDict* as_dict(MisplValue* v) {
    return (v && v->kind == MISPL_DICT) ? (MisplDict*)v->v.p : NULL;
}

static void append_quoted(MisplBuf* b, const char* s) {
    if (!s) s = "";
    mbuf_putc(b, '"');
    for (const char* p = s; *p; p++) {
        if (*p == '"') mbuf_append_n(b, "\"\"", 2);
        else mbuf_putc(b, *p);
    }
    mbuf_putc(b, '"');
}

static void append_value_repr(MisplBuf* b, MisplValue* v, int depth) {
    if (!v || v->kind == MISPL_UNKNOWN) {
        mbuf_putc(b, '?');
        return;
    }
    if (depth > 8) {
        mbuf_append(b, "...");
        return;
    }
    switch (v->kind) {
        case MISPL_STRING:
            append_quoted(b, v->v.s ? v->v.s : "");
            break;
        case MISPL_ARRAY: {
            MisplArray* a = as_array(v);
            mbuf_putc(b, '[');
            for (size_t i = 0; a && i < a->len; i++) {
                if (i > 0) mbuf_append(b, ", ");
                append_value_repr(b, a->items[i], depth + 1);
            }
            mbuf_putc(b, ']');
            break;
        }
        case MISPL_DICT: {
            MisplDict* d = as_dict(v);
            mbuf_putc(b, '{');
            for (size_t i = 0; d && i < d->len; i++) {
                if (i > 0) mbuf_append(b, ", ");
                append_quoted(b, d->keys[i]);
                mbuf_append(b, ": ");
                append_value_repr(b, d->values[i], depth + 1);
            }
            mbuf_putc(b, '}');
            break;
        }
        default:
            mbuf_append(b, val_to_cstr(v));
            break;
    }
}

/* ============================================================================
 * Native arrays and dictionaries
 * ============================================================================ */

static void array_reserve(MisplArray* a, size_t need) {
    if (!a || need <= a->cap) return;
    size_t cap = a->cap ? a->cap : 8;
    while (cap < need) cap *= 2;
    MisplValue** grown = (MisplValue**)mispl_malloc(cap * sizeof(MisplValue*));
    if (a->items && a->len > 0) memcpy(grown, a->items, a->len * sizeof(MisplValue*));
    a->items = grown;
    a->cap = cap;
}

static void array_push_raw(MisplArray* a, MisplValue* value) {
    array_reserve(a, a->len + 1);
    a->items[a->len++] = value ? value : mispl_unknown();
}

static void dict_reserve(MisplDict* d, size_t need) {
    if (!d || need <= d->cap) return;
    size_t cap = d->cap ? d->cap : 8;
    while (cap < need) cap *= 2;
    char** keys = (char**)mispl_malloc(cap * sizeof(char*));
    MisplValue** values = (MisplValue**)mispl_malloc(cap * sizeof(MisplValue*));
    if (d->len > 0) {
        memcpy(keys, d->keys, d->len * sizeof(char*));
        memcpy(values, d->values, d->len * sizeof(MisplValue*));
    }
    d->keys = keys;
    d->values = values;
    d->cap = cap;
}

static int dict_find(const MisplDict* d, const char* key) {
    if (!d || !key) return -1;
    for (size_t i = 0; i < d->len; i++) {
        if (strcmp(d->keys[i], key) == 0) return (int)i;
    }
    return -1;
}

static void dict_set_raw(MisplDict* d, const char* key, MisplValue* value) {
    if (!d) return;
    if (!key) key = "";
    int idx = dict_find(d, key);
    if (idx >= 0) {
        d->values[idx] = value ? value : mispl_unknown();
        return;
    }
    dict_reserve(d, d->len + 1);
    d->keys[d->len] = mispl_strdup(key);
    d->values[d->len] = value ? value : mispl_unknown();
    d->len++;
}

static MisplValue* make_empty_array(void) {
    MisplArray* a = (MisplArray*)mispl_malloc(sizeof(MisplArray));
    a->items = NULL;
    a->len = 0;
    a->cap = 0;
    MisplValue* v = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    v->kind = MISPL_ARRAY;
    v->v.p = a;
    return v;
}

static MisplValue* make_empty_dict(void) {
    MisplDict* d = (MisplDict*)mispl_malloc(sizeof(MisplDict));
    d->keys = NULL;
    d->values = NULL;
    d->len = 0;
    d->cap = 0;
    MisplValue* v = (MisplValue*)mispl_malloc(sizeof(MisplValue));
    v->kind = MISPL_DICT;
    v->v.p = d;
    return v;
}

MisplValue* mispl_make_array(int32_t argc, MisplValue** argv) {
    MisplValue* v = make_empty_array();
    MisplArray* a = as_array(v);
    for (int32_t i = 0; i < argc; i++) {
        array_push_raw(a, argv ? argv[i] : mispl_unknown());
    }
    return v;
}

MisplValue* mispl_make_dict(int32_t argc, MisplValue** argv) {
    MisplValue* v = make_empty_dict();
    MisplDict* d = as_dict(v);
    for (int32_t i = 0; i + 1 < argc; i += 2) {
        const char* key = val_to_cstr(argv ? argv[i] : NULL);
        MisplValue* value = argv ? argv[i + 1] : NULL;
        dict_set_raw(d, key, value);
    }
    return v;
}

/* ============================================================================
 * Structured error state (try / catch / throw)
 * ============================================================================ */

typedef struct {
    int active;
    char message[512];
    char code[64];
    char type[64];
    MisplValue* value;
} MisplErrorState;

static MisplErrorState g_error_state;
static MisplValue* g_last_error_captured = NULL;

static void error_set_fields(const char* message, const char* code, const char* type, MisplValue* value) {
    g_error_state.active = 1;
    snprintf(g_error_state.message, sizeof(g_error_state.message), "%s", message ? message : "");
    snprintf(g_error_state.code, sizeof(g_error_state.code), "%s", code ? code : "ERROR");
    snprintf(g_error_state.type, sizeof(g_error_state.type), "%s", type ? type : "Error");
    g_error_state.value = value ? value : mispl_unknown();
}

int32_t mispl_error_active(void) {
    return g_error_state.active ? 1 : 0;
}

void mispl_clear_error(void) {
    g_error_state.active = 0;
}

MisplValue* mispl_throw(MisplValue* value) {
    if (!value || value->kind == MISPL_UNKNOWN) {
        error_set_fields("Erreur", "THROW", "Error", value);
        return mispl_unknown();
    }
    if (value->kind == MISPL_DICT) {
        MisplDict* d = as_dict(value);
        int mi = dict_find(d, "Message");
        int ci = dict_find(d, "Code");
        int ti = dict_find(d, "Type");
        const char* message = mi >= 0 ? val_to_cstr(d->values[mi]) : val_to_cstr(value);
        const char* code = ci >= 0 ? val_to_cstr(d->values[ci]) : "THROW";
        const char* type = ti >= 0 ? val_to_cstr(d->values[ti]) : "Error";
        int vi = dict_find(d, "Value");
        MisplValue* payload = vi >= 0 ? d->values[vi] : value;
        error_set_fields(message, code, type, payload);
        return mispl_unknown();
    }
    if (value->kind == MISPL_STRING) {
        error_set_fields(val_to_cstr(value), "THROW", "Error", value);
        return mispl_unknown();
    }
    error_set_fields(val_to_cstr(value), "THROW", "Error", value);
    return mispl_unknown();
}

MisplValue* mispl_capture_error(void) {
    MisplValue* info = make_empty_dict();
    MisplDict* d = as_dict(info);
    dict_set_raw(d, "Message", mispl_str(g_error_state.message));
    dict_set_raw(d, "Code", mispl_str(g_error_state.code));
    dict_set_raw(d, "Type", mispl_str(g_error_state.type));
    dict_set_raw(d, "Value", g_error_state.value ? g_error_state.value : mispl_unknown());
    g_last_error_captured = info;
    g_error_state.active = 0;
    return info;
}

MisplValue* mispl_fatal_error(void) {
    fprintf(stderr, "Erreur MISPL non geree [%s] : %s\n",
            g_error_state.code[0] ? g_error_state.code : "ERROR",
            g_error_state.message[0] ? g_error_state.message : "Erreur");
    fflush(stderr);
    exit(1);
    return mispl_unknown();
}

static int val_to_double(MisplValue* v, double* out) {
    if (!v) return 0;
    if (v->kind == MISPL_INT) { *out = (double)v->v.i; return 1; }
    if (v->kind == MISPL_FLOAT) { *out = v->v.f; return 1; }
    if (v->kind == MISPL_BOOL) { *out = v->v.i ? 1.0 : 0.0; return 1; }
    if (v->kind == MISPL_STRING && v->v.s && *v->v.s) {
        char* end = NULL;
        double d = strtod(v->v.s, &end);
        if (end && *end == '\0') { *out = d; return 1; }
    }
    return 0;
}

static int val_to_int(MisplValue* v, int64_t* out) {
    if (!v) return 0;
    if (v->kind == MISPL_INT) { *out = v->v.i; return 1; }
    if (v->kind == MISPL_FLOAT) { *out = (int64_t)v->v.f; return 1; }
    if (v->kind == MISPL_BOOL) { *out = v->v.i ? 1 : 0; return 1; }
    if (v->kind == MISPL_STRING && v->v.s && *v->v.s) {
        char* end = NULL;
        long long x = strtoll(v->v.s, &end, 10);
        if (end && *end == '\0') { *out = (int64_t)x; return 1; }
    }
    return 0;
}

int32_t mispl_is_true(MisplValue* v) {
    if (!v) return 0;
    switch (v->kind) {
        case MISPL_UNKNOWN: return 0;
        case MISPL_BOOL:    return v->v.i != 0 ? 1 : 0;
        case MISPL_INT:     return v->v.i != 0 ? 1 : 0;
        case MISPL_FLOAT:   return v->v.f != 0.0 ? 1 : 0;
        case MISPL_STRING:  return (v->v.s && v->v.s[0] != '\0') ? 1 : 0;
        case MISPL_OBJ:     return 1;
        case MISPL_ARRAY:   return as_array(v) && as_array(v)->len > 0 ? 1 : 0;
        case MISPL_DICT:    return as_dict(v) && as_dict(v)->len > 0 ? 1 : 0;
        default:            return 0;
    }
}

/* ============================================================================
 * Arithmetic, string concatenation, unary & logical operators
 * ============================================================================ */

MisplValue* mispl_add(MisplValue* a, MisplValue* b) {
    if (!a) a = &g_unknown;
    if (!b) b = &g_unknown;

    if (a->kind == MISPL_STRING || b->kind == MISPL_STRING) {
        const char* sa = val_to_cstr(a);
        const char* sb = val_to_cstr(b);
        size_t la = strlen(sa);
        size_t lb = strlen(sb);
        char* buf = (char*)mispl_malloc(la + lb + 1);
        memcpy(buf, sa, la);
        memcpy(buf + la, sb, lb);
        buf[la + lb] = '\0';
        MisplValue* r = (MisplValue*)mispl_malloc(sizeof(MisplValue));
        r->kind = MISPL_STRING;
        r->v.s = buf;
        return r;
    }
    if (a->kind == MISPL_INT && b->kind == MISPL_INT) {
        return mispl_int(a->v.i + b->v.i);
    }
    double da = 0.0, db = 0.0;
    if (val_to_double(a, &da) && val_to_double(b, &db)) {
        return mispl_float(da + db);
    }
    return mispl_unknown();
}

MisplValue* mispl_sub(MisplValue* a, MisplValue* b) {
    if (!a || !b) return mispl_unknown();
    if (a->kind == MISPL_INT && b->kind == MISPL_INT) {
        return mispl_int(a->v.i - b->v.i);
    }
    double da = 0.0, db = 0.0;
    if (val_to_double(a, &da) && val_to_double(b, &db)) {
        return mispl_float(da - db);
    }
    return mispl_unknown();
}

MisplValue* mispl_mul(MisplValue* a, MisplValue* b) {
    if (!a || !b) return mispl_unknown();
    if (a->kind == MISPL_INT && b->kind == MISPL_INT) {
        return mispl_int(a->v.i * b->v.i);
    }
    double da = 0.0, db = 0.0;
    if (val_to_double(a, &da) && val_to_double(b, &db)) {
        return mispl_float(da * db);
    }
    return mispl_unknown();
}

MisplValue* mispl_div(MisplValue* a, MisplValue* b) {
    if (!a || !b) return mispl_unknown();
    double da = 0.0, db = 0.0;
    if (val_to_double(a, &da) && val_to_double(b, &db)) {
        if (db == 0.0) return mispl_unknown();
        if (a->kind == MISPL_INT && b->kind == MISPL_INT && b->v.i != 0 && (a->v.i % b->v.i == 0)) {
            return mispl_int(a->v.i / b->v.i);
        }
        return mispl_float(da / db);
    }
    return mispl_unknown();
}

MisplValue* mispl_neg(MisplValue* a) {
    if (!a) return mispl_unknown();
    if (a->kind == MISPL_INT) return mispl_int(-a->v.i);
    if (a->kind == MISPL_FLOAT) return mispl_float(-a->v.f);
    double d = 0.0;
    if (val_to_double(a, &d)) return mispl_float(-d);
    return mispl_unknown();
}

MisplValue* mispl_pos(MisplValue* a) {
    return a ? a : mispl_unknown();
}

MisplValue* mispl_not(MisplValue* a) {
    return mispl_bool(!mispl_is_true(a));
}

/* ============================================================================
 * Comparisons
 * ============================================================================ */

static int mispl_compare(MisplValue* a, MisplValue* b, int* comparable) {
    *comparable = 1;
    if (!a) a = &g_unknown;
    if (!b) b = &g_unknown;

    if (a->kind == MISPL_UNKNOWN && b->kind == MISPL_UNKNOWN) return 0;
    if (a->kind == MISPL_UNKNOWN || b->kind == MISPL_UNKNOWN) {
        *comparable = 0;
        return 0;
    }
    if (a->kind == MISPL_BOOL && b->kind == MISPL_BOOL) {
        return (a->v.i > b->v.i) - (a->v.i < b->v.i);
    }
    if ((a->kind == MISPL_INT || a->kind == MISPL_FLOAT) &&
        (b->kind == MISPL_INT || b->kind == MISPL_FLOAT)) {
        if (a->kind == MISPL_INT && b->kind == MISPL_INT) {
            return (a->v.i > b->v.i) - (a->v.i < b->v.i);
        }
        double da = (a->kind == MISPL_INT) ? (double)a->v.i : a->v.f;
        double db = (b->kind == MISPL_INT) ? (double)b->v.i : b->v.f;
        return (da > db) - (da < db);
    }
    return strcmp(val_to_cstr(a), val_to_cstr(b));
}

MisplValue* mispl_eq(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(cmp_ok && c == 0);
}

MisplValue* mispl_neq(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(!cmp_ok || c != 0);
}

MisplValue* mispl_lt(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(cmp_ok && c < 0);
}

MisplValue* mispl_le(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(cmp_ok && c <= 0);
}

MisplValue* mispl_gt(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(cmp_ok && c > 0);
}

MisplValue* mispl_ge(MisplValue* a, MisplValue* b) {
    int cmp_ok = 0;
    int c = mispl_compare(a, b, &cmp_ok);
    return mispl_bool(cmp_ok && c >= 0);
}

/* ============================================================================
 * Member access, method calls & enum indexing
 * ============================================================================ */

/* Builds the dotted context path "base.member". When base is empty (leading
 * dot in MISPL, e.g. `.Order.Id`) the path is just "member" so that context
 * entries can be seeded naturally with --ctx Order.Id=... (or Id=...). */
static char* join_member_path(const char* base, const char* member) {
    if (!member) member = "";
    size_t lb = base ? strlen(base) : 0;
    size_t lm = strlen(member);
    if (lb == 0) {
        char* root = (char*)mispl_malloc(lm + 1);
        memcpy(root, member, lm + 1);
        return root;
    }
    char* path = (char*)mispl_malloc(lb + 1 + lm + 1);
    memcpy(path, base, lb);
    path[lb] = '.';
    memcpy(path + lb + 1, member, lm + 1);
    return path;
}

MisplValue* mispl_get_member(MisplValue* obj, const char* name) {
    if (obj && obj->kind == MISPL_DICT) {
        MisplDict* d = as_dict(obj);
        int idx = dict_find(d, name ? name : "");
        return idx >= 0 ? d->values[idx] : mispl_unknown();
    }
    if (obj && obj->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(obj);
        if (name && (mispl_stricmp(name, "Length") == 0 || mispl_stricmp(name, "Len") == 0)) {
            return mispl_int((int64_t)a->len);
        }
        return mispl_unknown();
    }
    const char* base = "";
    if (obj && obj->kind == MISPL_OBJ && obj->v.s) {
        base = obj->v.s;
    }
    char* path = join_member_path(base, name);
    MisplValue* found = mispl_ctx_get(path);
    if (found) return found;
    if (mispl_ctx_has_prefix(path)) return mispl_obj(path);
    return mispl_unknown();
}

/* Assignment to a (possibly dotted) member path: a.b.c := v  or  .c := v.
 * The dynamic context store is updated so a subsequent get_member sees it. */
MisplValue* mispl_set_member(MisplValue* obj, const char* name, MisplValue* val) {
    if (obj && obj->kind == MISPL_DICT) {
        dict_set_raw(as_dict(obj), name ? name : "", val);
        return val ? val : mispl_unknown();
    }
    if (obj && obj->kind == MISPL_ARRAY) {
        return mispl_unknown();
    }
    const char* base = "";
    if (obj && obj->kind == MISPL_OBJ && obj->v.s) {
        base = obj->v.s;
    }
    char* path = join_member_path(base, name);
    mispl_ctx_set(path, val ? val : &g_unknown);
    return val;
}

MisplValue* mispl_call_method(MisplValue* obj, const char* name, int32_t argc, MisplValue** argv) {
    const char* base = "";
    if (obj && obj->kind == MISPL_OBJ && obj->v.s) {
        base = obj->v.s;
    }
    char* path = join_member_path(base, name ? name : "");

    /* Check exact call override like .Order.Object.PIN("I_DEMO") */
    if (argc > 0 && argv) {
        size_t buf_len = strlen(path) + 3;
        for (int32_t i = 0; i < argc; i++) {
            buf_len += strlen(val_to_cstr(argv[i])) + 2;
        }
        char* full = (char*)mispl_malloc(buf_len);
        strcpy(full, path);
        strcat(full, "(");
        for (int32_t i = 0; i < argc; i++) {
            if (i > 0) strcat(full, ",");
            strcat(full, val_to_cstr(argv[i]));
        }
        strcat(full, ")");
        MisplValue* exact = mispl_ctx_get(full);
        if (exact) return exact;
    }

    MisplValue* found = mispl_ctx_get(path);
    if (found) return found;
    if (mispl_ctx_has_prefix(path)) return mispl_obj(path);
    return mispl_unknown();
}

MisplValue* mispl_index(MisplValue* target, MisplValue* key) {
    if (target && target->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(target);
        int64_t idx = 0;
        if (!key || !val_to_int(key, &idx)) return mispl_unknown();
        if (idx < 0) idx += (int64_t)a->len;
        if (idx < 0 || (size_t)idx >= a->len) return mispl_unknown();
        return a->items[idx];
    }
    if (target && target->kind == MISPL_DICT) {
        if (!key) return mispl_unknown();
        MisplDict* d = as_dict(target);
        int idx = dict_find(d, val_to_cstr(key));
        return idx >= 0 ? d->values[idx] : mispl_unknown();
    }
    if (!key) return mispl_unknown();
    /* Enum indexing like MailPriority["High"] -> "High" */
    if (key->kind == MISPL_STRING) return key;
    return mispl_str(val_to_cstr(key));
}

MisplValue* mispl_set_index(MisplValue* target, MisplValue* key, MisplValue* value) {
    if (!target || !key) return mispl_unknown();
    if (value == NULL) value = mispl_unknown();
    if (target->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(target);
        int64_t idx = 0;
        if (!val_to_int(key, &idx)) return mispl_unknown();
        if (idx < 0) idx += (int64_t)a->len;
        if (idx < 0) return mispl_unknown();
        if ((size_t)idx >= a->len) {
            array_reserve(a, (size_t)idx + 1);
            while (a->len <= (size_t)idx) a->items[a->len++] = mispl_unknown();
        }
        a->items[idx] = value;
        return value;
    }
    if (target->kind == MISPL_DICT) {
        dict_set_raw(as_dict(target), val_to_cstr(key), value);
        return value;
    }
    return mispl_unknown();
}

static const char* get_sep(MisplValue* v);

/* ============================================================================
 * Mathematics (basic floating-point / integer library)
 * ============================================================================ */

static int math_arg_double(int32_t argc, MisplValue** argv, int index, double* out) {
    return argc > index && argv && argv[index] && val_to_double(argv[index], out);
}

static MisplValue* math_float(double value) {
    if (!isfinite(value)) return mispl_unknown();
    return mispl_float(value);
}

static MisplValue* fn_abs(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    if (argv[0]->kind == MISPL_INT) {
        if (argv[0]->v.i == INT64_MIN) return mispl_float(9223372036854775808.0);
        int64_t x = argv[0]->v.i;
        return mispl_int(x < 0 ? -x : x);
    }
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    return math_float(fabs(x));
}

static MisplValue* fn_sign(int32_t argc, MisplValue** argv) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) || isnan(x)) return mispl_unknown();
    if (x > 0.0) return mispl_int(1);
    if (x < 0.0) return mispl_int(-1);
    return mispl_int(0);
}

static MisplValue* fn_minmax(int32_t argc, MisplValue** argv, int want_max) {
    if (argc < 1 || !argv) return mispl_unknown();
    int all_int = 1;
    double best = 0.0;
    int64_t best_i = 0;
    int have = 0;
    for (int32_t i = 0; i < argc; i++) {
        double d = 0.0;
        if (!argv[i] || !val_to_double(argv[i], &d)) return mispl_unknown();
        if (argv[i]->kind != MISPL_INT) all_int = 0;
        if (!have || (want_max ? d > best : d < best)) {
            best = d;
            best_i = (argv[i]->kind == MISPL_INT) ? argv[i]->v.i : 0;
            have = 1;
        }
    }
    if (!have) return mispl_unknown();
    if (all_int) {
        for (int32_t i = 0; i < argc; i++) {
            int64_t v = argv[i]->v.i;
            if (i == 0 || (want_max ? v > best_i : v < best_i)) best_i = v;
        }
        return mispl_int(best_i);
    }
    return math_float(best);
}

static MisplValue* fn_clamp(int32_t argc, MisplValue** argv) {
    if (argc < 3) return mispl_unknown();
    double x = 0.0, lo = 0.0, hi = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) ||
        !math_arg_double(argc, argv, 1, &lo) ||
        !math_arg_double(argc, argv, 2, &hi)) return mispl_unknown();
    if (lo > hi) {
        double tmp = lo;
        lo = hi;
        hi = tmp;
    }
    double r = x < lo ? lo : (x > hi ? hi : x);
    if (argv[0]->kind == MISPL_INT && argv[1]->kind == MISPL_INT && argv[2]->kind == MISPL_INT) {
        return mispl_int((int64_t)r);
    }
    return math_float(r);
}

static MisplValue* fn_round(int32_t argc, MisplValue** argv) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    if (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
        int64_t digits = 0;
        if (!val_to_int(argv[1], &digits)) return mispl_unknown();
        if (digits < -15) digits = -15;
        if (digits > 15) digits = 15;
        double scale = pow(10.0, (double)digits);
        return math_float(round(x * scale) / scale);
    }
    if (!isfinite(x)) return mispl_unknown();
    double r = round(x);
    if (r < (double)INT64_MIN || r > (double)INT64_MAX) return mispl_unknown();
    return mispl_int((int64_t)r);
}

static MisplValue* fn_rounding(int32_t argc, MisplValue** argv, int mode) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) || !isfinite(x)) return mispl_unknown();
    double r;
    switch (mode) {
        case 0: r = floor(x); break;
        case 1: r = ceil(x); break;
        default: r = trunc(x); break;
    }
    if (r < (double)INT64_MIN || r > (double)INT64_MAX) return mispl_unknown();
    return mispl_int((int64_t)r);
}

static MisplValue* fn_frac(int32_t argc, MisplValue** argv) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    return math_float(x - trunc(x));
}

static MisplValue* fn_mod(int32_t argc, MisplValue** argv) {
    if (argc < 2) return mispl_unknown();
    double a = 0.0, b = 0.0;
    if (!math_arg_double(argc, argv, 0, &a) || !math_arg_double(argc, argv, 1, &b)) return mispl_unknown();
    if (b == 0.0) return mispl_unknown();
    if (argv[0]->kind == MISPL_INT && argv[1]->kind == MISPL_INT) {
        int64_t ia = argv[0]->v.i, ib = argv[1]->v.i;
        if (ib == 0) return mispl_unknown();
        int64_t r = ia % ib;
        if (r != 0 && ((r < 0) != (ib < 0))) r += ib;
        return mispl_int(r);
    }
    double r = fmod(a, b);
    if (r != 0.0 && ((r < 0.0) != (b < 0.0))) r += b;
    return math_float(r);
}

static MisplValue* fn_sqrt(int32_t argc, MisplValue** argv, int cubic) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    if (!cubic && x < 0.0) return mispl_unknown();
    return math_float(cubic ? cbrt(x) : sqrt(x));
}

static MisplValue* fn_pow(int32_t argc, MisplValue** argv) {
    double x = 0.0, y = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) || !math_arg_double(argc, argv, 1, &y)) return mispl_unknown();
    return math_float(pow(x, y));
}

static MisplValue* fn_exp(int32_t argc, MisplValue** argv) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    return math_float(exp(x));
}

static MisplValue* fn_log(int32_t argc, MisplValue** argv, int mode) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) || x <= 0.0) return mispl_unknown();
    if (mode == 0 && argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
        double base = 0.0;
        if (!math_arg_double(argc, argv, 1, &base) || base <= 0.0 || base == 1.0) return mispl_unknown();
        return math_float(log(x) / log(base));
    }
    if (mode == 1) return math_float(log10(x));
    if (mode == 2) return math_float(log2(x));
    return math_float(log(x));
}

static MisplValue* fn_trig(int32_t argc, MisplValue** argv, int mode) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    double r;
    switch (mode) {
        case 0: r = sin(x); break;
        case 1: r = cos(x); break;
        case 2: r = tan(x); break;
        case 3:
            if (x < -1.0 || x > 1.0) return mispl_unknown();
            r = asin(x); break;
        case 4:
            if (x < -1.0 || x > 1.0) return mispl_unknown();
            r = acos(x); break;
        case 5: r = atan(x); break;
        case 6: r = sinh(x); break;
        case 7: r = cosh(x); break;
        case 8: r = tanh(x); break;
        case 9: r = asinh(x); break;
        case 10:
            if (x < 1.0) return mispl_unknown();
            r = acosh(x); break;
        default:
            if (x <= -1.0 || x >= 1.0) return mispl_unknown();
            r = atanh(x); break;
    }
    return math_float(r);
}

static MisplValue* fn_atan2(int32_t argc, MisplValue** argv) {
    double y = 0.0, x = 0.0;
    if (!math_arg_double(argc, argv, 0, &y) || !math_arg_double(argc, argv, 1, &x)) return mispl_unknown();
    return math_float(atan2(y, x));
}

static MisplValue* fn_hypot(int32_t argc, MisplValue** argv) {
    double x = 0.0, y = 0.0;
    if (!math_arg_double(argc, argv, 0, &x) || !math_arg_double(argc, argv, 1, &y)) return mispl_unknown();
    return math_float(hypot(x, y));
}

static MisplValue* fn_degrees(int32_t argc, MisplValue** argv, int to_radians) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_unknown();
    const double pi = 3.14159265358979323846;
    return math_float(to_radians ? x * pi / 180.0 : x * 180.0 / pi);
}

static MisplValue* fn_factorial(int32_t argc, MisplValue** argv) {
    int64_t n = 0;
    if (argc < 1 || !argv[0] || !val_to_int(argv[0], &n)) return mispl_unknown();
    if (n < 0 || n > 20) return mispl_unknown();
    int64_t r = 1;
    for (int64_t i = 2; i <= n; i++) r *= i;
    return mispl_int(r);
}

static int64_t gcd64(int64_t a, int64_t b) {
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b != 0) {
        int64_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static MisplValue* fn_gcd(int32_t argc, MisplValue** argv) {
    int64_t a = 0, b = 0;
    if (argc < 2 || !val_to_int(argv[0], &a) || !val_to_int(argv[1], &b)) return mispl_unknown();
    return mispl_int(gcd64(a, b));
}

static MisplValue* fn_lcm(int32_t argc, MisplValue** argv) {
    int64_t a = 0, b = 0;
    if (argc < 2 || !val_to_int(argv[0], &a) || !val_to_int(argv[1], &b)) return mispl_unknown();
    if (a == 0 || b == 0) return mispl_int(0);
    int64_t g = gcd64(a, b);
    int64_t aa = a < 0 ? -a : a;
    int64_t bb = b < 0 ? -b : b;
    if (aa / g > INT64_MAX / bb) return mispl_unknown();
    return mispl_int((aa / g) * bb);
}

static MisplValue* fn_is_finite(int32_t argc, MisplValue** argv) {
    double x = 0.0;
    if (!math_arg_double(argc, argv, 0, &x)) return mispl_bool(0);
    return mispl_bool(isfinite(x) ? 1 : 0);
}

/* ============================================================================
 * File system I/O (handle-based streams and path helpers)
 * ============================================================================ */

static char* file_dup_cstr(const char* s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char* copy = (char*)malloc(len + 1);
    if (!copy) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    memcpy(copy, s, len + 1);
    return copy;
}

static FILE* file_from_arg(MisplValue* v, int* slot_out) {
    int64_t handle = 0;
    if (!v || !val_to_int(v, &handle)) return NULL;
    if (handle < 1 || handle > MISPL_MAX_FILES) return NULL;
    FILE* f = g_open_files[handle - 1];
    if (!f) return NULL;
    if (slot_out) *slot_out = (int)(handle - 1);
    return f;
}

static int mode_is_valid(const char* mode) {
    if (!mode || !mode[0]) return 0;
    if (!(mode[0] == 'r' || mode[0] == 'w' || mode[0] == 'a')) return 0;
    for (const char* p = mode + 1; *p; p++) {
        if (!strchr("+bt", *p)) return 0;
    }
    return 1;
}

static char* stream_read_all_alloc(FILE* f) {
    MisplBuf b;
    mbuf_init(&b);
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        mbuf_append_n(&b, chunk, n);
    }
    if (ferror(f)) {
        mbuf_free(&b);
        return NULL;
    }
    return mbuf_take(&b);
}

static char* read_line_alloc(FILE* f, int* at_eof, int* io_error) {
    *at_eof = 0;
    *io_error = 0;
    MisplBuf b;
    mbuf_init(&b);
    int any = 0;
    int c;
    while ((c = fgetc(f)) != EOF) {
        any = 1;
        if (c == '\n') break;
        mbuf_putc(&b, (char)c);
    }
    if (ferror(f)) {
        *io_error = 1;
        mbuf_free(&b);
        return NULL;
    }
    if (!any) {
        *at_eof = 1;
        mbuf_free(&b);
        return NULL;
    }
    if (b.len > 0 && b.data[b.len - 1] == '\r') {
        b.len--;
        b.data[b.len] = '\0';
    }
    return mbuf_take(&b);
}

static MisplValue* fn_file_open(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileOpen: chemin manquant");
        return mispl_unknown();
    }
    const char* path = val_to_cstr(argv[0]);
    const char* mode = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                       ? val_to_cstr(argv[1]) : "r";
    if (!mode || !mode[0]) mode = "r";
    if (!mode_is_valid(mode)) {
        mispl_set_last_error("FileOpen: mode invalide '%s' (attendu: r, w, a, r+, w+, a+, avec b)", mode);
        return mispl_unknown();
    }
    int slot = -1;
    for (int i = 0; i < MISPL_MAX_FILES; i++) {
        if (!g_open_files[i]) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        mispl_set_last_error("FileOpen: trop de fichiers ouverts (max %d)", MISPL_MAX_FILES);
        return mispl_unknown();
    }
    FILE* f = fopen(path, mode);
    if (!f) {
        mispl_set_errno_error("FileOpen", path);
        return mispl_unknown();
    }
    g_open_files[slot] = f;
    return mispl_int(slot + 1);
}

static MisplValue* fn_file_close(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    int slot = -1;
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], &slot) : NULL;
    if (!f) {
        mispl_set_last_error("FileClose: descripteur invalide ou deja ferme");
        return mispl_bool(0);
    }
    g_open_files[slot] = NULL;
    if (fclose(f) != 0) {
        mispl_set_last_error("FileClose: %s", strerror(errno));
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_close_all(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    mispl_clear_last_error();
    for (int i = 0; i < MISPL_MAX_FILES; i++) {
        if (g_open_files[i]) {
            fclose(g_open_files[i]);
            g_open_files[i] = NULL;
        }
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_read(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], NULL) : NULL;
    if (!f) {
        mispl_set_last_error("FileRead: descripteur invalide");
        return mispl_unknown();
    }
    char* data = stream_read_all_alloc(f);
    if (!data) {
        mispl_set_last_error("FileRead: %s", strerror(errno));
        return mispl_unknown();
    }
    MisplValue* r = mispl_str(data);
    free(data);
    return r;
}

static MisplValue* fn_file_read_line(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], NULL) : NULL;
    if (!f) {
        mispl_set_last_error("FileReadLine: descripteur invalide");
        return mispl_unknown();
    }
    int at_eof = 0, io_error = 0;
    char* line = read_line_alloc(f, &at_eof, &io_error);
    if (io_error) {
        mispl_set_last_error("FileReadLine: %s", strerror(errno));
        return mispl_unknown();
    }
    if (at_eof) return mispl_unknown();
    MisplValue* r = mispl_str(line);
    free(line);
    return r;
}

static MisplValue* fn_file_eof(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], NULL) : NULL;
    if (!f) return mispl_bool(0);
    int c = fgetc(f);
    if (c == EOF) return mispl_bool(1);
    ungetc(c, f);
    return mispl_bool(0);
}

static MisplValue* fn_file_read_all(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileReadAll: chemin manquant");
        return mispl_unknown();
    }
    const char* path = val_to_cstr(argv[0]);
    FILE* f = fopen(path, "rb");
    if (!f) {
        mispl_set_errno_error("FileReadAll", path);
        return mispl_unknown();
    }
    char* data = stream_read_all_alloc(f);
    if (!data) {
        mispl_set_errno_error("FileReadAll", path);
        fclose(f);
        return mispl_unknown();
    }
    fclose(f);
    MisplValue* r = mispl_str(data);
    free(data);
    return r;
}

static MisplValue* fn_file_write(int32_t argc, MisplValue** argv, int newline) {
    mispl_clear_last_error();
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], NULL) : NULL;
    if (!f) {
        mispl_set_last_error("FileWrite: descripteur invalide");
        return mispl_bool(0);
    }
    const char* text = (argc >= 2 && argv[1]) ? val_to_cstr(argv[1]) : "";
    size_t len = strlen(text);
    int ok = 1;
    if (len > 0 && fwrite(text, 1, len, f) != len) ok = 0;
    if (ok && newline && fputc('\n', f) == EOF) ok = 0;
    if (ok && fflush(f) != 0) ok = 0;
    if (!ok) {
        mispl_set_last_error("FileWrite: %s", strerror(errno));
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_write_all(int32_t argc, MisplValue** argv, int append) {
    mispl_clear_last_error();
    if (argc < 2 || !argv[0] || !argv[1] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("%s: chemin ou contenu manquant", append ? "FileAppendAll" : "FileWriteAll");
        return mispl_bool(0);
    }
    const char* path = val_to_cstr(argv[0]);
    const char* text = val_to_cstr(argv[1]);
    FILE* f = fopen(path, append ? "ab" : "wb");
    if (!f) {
        mispl_set_errno_error(append ? "FileAppendAll" : "FileWriteAll", path);
        return mispl_bool(0);
    }
    size_t len = strlen(text);
    int ok = (len == 0 || fwrite(text, 1, len, f) == len);
    if (fclose(f) != 0) ok = 0;
    if (!ok) {
        mispl_set_errno_error(append ? "FileAppendAll" : "FileWriteAll", path);
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_exists(int32_t argc, MisplValue** argv, int kind) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_bool(0);
    const char* path = val_to_cstr(argv[0]);
    struct stat st;
    if (stat(path, &st) != 0) return mispl_bool(0);
    if (kind == 1) return mispl_bool(S_ISREG(st.st_mode) ? 1 : 0);
    if (kind == 2) return mispl_bool(S_ISDIR(st.st_mode) ? 1 : 0);
    return mispl_bool(1);
}

static MisplValue* fn_file_size(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileSize: chemin manquant");
        return mispl_unknown();
    }
    const char* path = val_to_cstr(argv[0]);
    struct stat st;
    if (stat(path, &st) != 0) {
        mispl_set_errno_error("FileSize", path);
        return mispl_unknown();
    }
    return mispl_int((int64_t)st.st_size);
}

static MisplValue* fn_file_delete(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileDelete: chemin manquant");
        return mispl_bool(0);
    }
    const char* path = val_to_cstr(argv[0]);
    if (remove(path) != 0) {
        mispl_set_errno_error("FileDelete", path);
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_rename(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 2 || !argv[0] || !argv[1] || argv[0]->kind == MISPL_UNKNOWN || argv[1]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileRename: chemins source et destination requis");
        return mispl_bool(0);
    }
    const char* old_path = val_to_cstr(argv[0]);
    const char* new_path = val_to_cstr(argv[1]);
    if (rename(old_path, new_path) != 0) {
        mispl_set_last_error("FileRename '%s' -> '%s': %s", old_path, new_path, strerror(errno));
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static int copy_file_impl(const char* src, const char* dst) {
    FILE* in = fopen(src, "rb");
    if (!in) {
        mispl_set_errno_error("FileCopy", src);
        return 0;
    }
    FILE* out = fopen(dst, "wb");
    if (!out) {
        mispl_set_errno_error("FileCopy", dst);
        fclose(in);
        return 0;
    }
    char buf[8192];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = 0;
            break;
        }
    }
    if (ferror(in)) ok = 0;
    if (fclose(out) != 0) ok = 0;
    fclose(in);
    if (!ok) {
        mispl_set_errno_error("FileCopy", dst);
        remove(dst);
        return 0;
    }
    return 1;
}

static MisplValue* fn_file_copy(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 2 || !argv[0] || !argv[1] || argv[0]->kind == MISPL_UNKNOWN || argv[1]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileCopy: chemins source et destination requis");
        return mispl_bool(0);
    }
    return mispl_bool(copy_file_impl(val_to_cstr(argv[0]), val_to_cstr(argv[1])));
}

static MisplValue* fn_file_move(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 2 || !argv[0] || !argv[1] || argv[0]->kind == MISPL_UNKNOWN || argv[1]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileMove: chemins source et destination requis");
        return mispl_bool(0);
    }
    const char* old_path = val_to_cstr(argv[0]);
    const char* new_path = val_to_cstr(argv[1]);
    if (rename(old_path, new_path) == 0) return mispl_bool(1);
    /* Repli multi-périphériques : copie puis suppression de la source. */
    if (!copy_file_impl(old_path, new_path)) return mispl_bool(0);
    if (remove(old_path) != 0) {
        mispl_set_errno_error("FileMove", old_path);
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static int mkdir_portable(const char* path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static int rmdir_portable(const char* path) {
#ifdef _WIN32
    return _rmdir(path);
#else
    return rmdir(path);
#endif
}

static MisplValue* fn_file_mkdir(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileMkdir: chemin manquant");
        return mispl_bool(0);
    }
    const char* path = val_to_cstr(argv[0]);
    if (mkdir_portable(path) != 0) {
        mispl_set_errno_error("FileMkdir", path);
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static MisplValue* fn_file_mkdirs(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileMkdirs: chemin manquant");
        return mispl_bool(0);
    }
    char* tmp = file_dup_cstr(val_to_cstr(argv[0]));
    size_t len = strlen(tmp);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char saved = tmp[i];
            tmp[i] = '\0';
            if (tmp[0] && !(strlen(tmp) == 2 && tmp[1] == ':')) {
                if (mkdir_portable(tmp) != 0 && errno != EEXIST) {
                    mispl_set_errno_error("FileMkdirs", tmp);
                    free(tmp);
                    return mispl_bool(0);
                }
            }
            tmp[i] = saved;
        }
    }
    if (mkdir_portable(tmp) != 0 && errno != EEXIST) {
        mispl_set_errno_error("FileMkdirs", tmp);
        free(tmp);
        return mispl_bool(0);
    }
    free(tmp);
    return mispl_bool(1);
}

static MisplValue* fn_file_rmdir(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) {
        mispl_set_last_error("FileRmdir: chemin manquant");
        return mispl_bool(0);
    }
    const char* path = val_to_cstr(argv[0]);
    if (rmdir_portable(path) != 0) {
        mispl_set_errno_error("FileRmdir", path);
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static int cmp_cstr_ptr(const void* a, const void* b) {
    const char* sa = *(const char* const*)a;
    const char* sb = *(const char* const*)b;
    return strcmp(sa, sb);
}

static MisplValue* fn_file_list(int32_t argc, MisplValue** argv) {
    mispl_clear_last_error();
    const char* path = (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN)
                       ? val_to_cstr(argv[0]) : ".";
    const char* sep = (argc >= 2) ? get_sep(argv[1]) : ",";
    DIR* dir = opendir(path);
    if (!dir) {
        mispl_set_errno_error("FileList", path);
        return mispl_unknown();
    }
    char** names = NULL;
    size_t count = 0, cap = 0;
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        if (count == cap) {
            cap = cap ? cap * 2 : 32;
            char** grown = (char**)realloc(names, cap * sizeof(char*));
            if (!grown) {
                fprintf(stderr, "MISPL runtime: out of memory\n");
                exit(1);
            }
            names = grown;
        }
        names[count++] = file_dup_cstr(entry->d_name);
    }
    closedir(dir);
    qsort(names, count, sizeof(char*), cmp_cstr_ptr);
    MisplBuf b;
    mbuf_init(&b);
    for (size_t i = 0; i < count; i++) {
        if (i > 0) mbuf_append(&b, sep);
        mbuf_append(&b, names[i]);
        free(names[i]);
    }
    free(names);
    return mbuf_to_value(&b);
}

static MisplValue* fn_file_seek(int32_t argc, MisplValue** argv, int op) {
    mispl_clear_last_error();
    FILE* f = (argc >= 1) ? file_from_arg(argv[0], NULL) : NULL;
    if (!f) {
        mispl_set_last_error("FileSeek: descripteur invalide");
        return mispl_unknown();
    }
    if (op == 0 || op == 1) {
        int64_t offset = 0;
        if (op == 1) {
            rewind(f);
            return mispl_bool(1);
        }
        if (argc < 2 || !argv[1] || !val_to_int(argv[1], &offset)) return mispl_bool(0);
        if (fseek(f, (long)offset, SEEK_SET) != 0) {
            mispl_set_errno_error("FileSeek", "");
            return mispl_bool(0);
        }
        return mispl_bool(1);
    }
    if (op == 2) {
        long pos = ftell(f);
        if (pos < 0) {
            mispl_set_errno_error("FileTell", "");
            return mispl_unknown();
        }
        return mispl_int((int64_t)pos);
    }
    if (fflush(f) != 0) {
        mispl_set_errno_error("FileFlush", "");
        return mispl_bool(0);
    }
    return mispl_bool(1);
}

static const char* last_path_separator(const char* path) {
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    if (!slash) return backslash;
    if (!backslash) return slash;
    return slash > backslash ? slash : backslash;
}

static MisplValue* fn_file_path(int32_t argc, MisplValue** argv, int mode) {
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_str("");
    const char* a = val_to_cstr(argv[0]);
    if (mode == 0) { /* FilePathJoin(a, b) */
        const char* b = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) ? val_to_cstr(argv[1]) : "";
        if (!a[0]) return mispl_str(b);
        if (!b[0]) return mispl_str(a);
        if (b[0] == '/' || b[0] == '\\') return mispl_str(b);
        size_t la = strlen(a);
        char sep = '/';
#ifdef _WIN32
        sep = '\\';
#endif
        MisplBuf out;
        mbuf_init(&out);
        mbuf_append(&out, a);
        if (a[la - 1] != '/' && a[la - 1] != '\\') mbuf_putc(&out, sep);
        mbuf_append(&out, b);
        return mbuf_to_value(&out);
    }
    const char* sep = last_path_separator(a);
    if (mode == 1) { /* FilePathName */
        return mispl_str(sep ? sep + 1 : a);
    }
    if (mode == 2) { /* FilePathDir */
        if (!sep) return mispl_str(".");
        if (sep == a) return mispl_str("/");
        size_t len = (size_t)(sep - a);
        char* dir = (char*)malloc(len + 1);
        if (!dir) {
            fprintf(stderr, "MISPL runtime: out of memory\n");
            exit(1);
        }
        memcpy(dir, a, len);
        dir[len] = '\0';
        MisplValue* v = mispl_str(dir);
        free(dir);
        return v;
    }
    /* FilePathExt */
    const char* name = sep ? sep + 1 : a;
    const char* dot = strrchr(name, '.');
    if (!dot || dot == name) return mispl_str("");
    return mispl_str(dot);
}

/* ============================================================================
 * Console layout, text formatting and extended Message(...)
 * ============================================================================ */

static void append_fill_n(MisplBuf* b, const char* fill, size_t n) {
    if (n == 0) return;
    if (!fill || !fill[0]) fill = " ";
    size_t fill_len = strlen(fill);
    size_t done = 0;
    while (done < n) {
        size_t take = n - done;
        if (take > fill_len) take = fill_len;
        mbuf_append_n(b, fill, take);
        done += take;
    }
}

static char* pad_text_alloc(const char* text, int64_t width, const char* align, const char* fill) {
    size_t len = strlen(text);
    if (width < 0) width = 0;
    if (width > MISPL_MAX_TEXT_WIDTH) width = MISPL_MAX_TEXT_WIDTH;
    if ((size_t)width <= len) return file_dup_cstr(text);
    size_t diff = (size_t)width - len;
    int mode = 0;
    if (align && align[0]) {
        if (mispl_stricmp(align, "RIGHT") == 0 || mispl_stricmp(align, "DROITE") == 0 || strcmp(align, ">") == 0) {
            mode = 1;
        } else if (mispl_stricmp(align, "CENTER") == 0 || mispl_stricmp(align, "CENTRE") == 0 || strcmp(align, "^") == 0) {
            mode = 2;
        }
    }
    size_t left = 0, right = 0;
    if (mode == 1) {
        left = diff;
    } else if (mode == 2) {
        left = diff / 2;
        right = diff - left;
    } else {
        right = diff;
    }
    if (!fill || !fill[0]) fill = " ";
    MisplBuf b;
    mbuf_init(&b);
    append_fill_n(&b, fill, left);
    mbuf_append_n(&b, text, len);
    append_fill_n(&b, fill, right);
    return mbuf_take(&b);
}

static MisplValue* fn_message(int32_t argc, MisplValue** argv, int newline) {
    MisplBuf out;
    mbuf_init(&out);
    if (argc >= 1) {
        const char* text = val_to_cstr(argv[0]);
        char* padded = NULL;
        int64_t width = 0;
        int has_width = 0;
        const char* align = "LEFT";
        const char* fill = " ";
        const char* style = NULL;

        if (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
            int64_t w = 0;
            if (val_to_int(argv[1], &w)) {
                width = w;
                has_width = 1;
            }
        }
        if (argc >= 3 && argv[2] && argv[2]->kind != MISPL_UNKNOWN) align = val_to_cstr(argv[2]);
        if (argc >= 4 && argv[3] && argv[3]->kind != MISPL_UNKNOWN) {
            fill = val_to_cstr(argv[3]);
            if (!fill || !fill[0]) fill = " ";
        }
        if (argc >= 5 && argv[4] && argv[4]->kind != MISPL_UNKNOWN) style = val_to_cstr(argv[4]);
        if (has_width && width > (int64_t)strlen(text)) {
            padded = pad_text_alloc(text, width, align, fill);
        }
        const char* content = padded ? padded : text;
        const char* code = NULL;
        if (style && style[0]) {
            if (mispl_stricmp(style, "BOLD") == 0 || mispl_stricmp(style, "GRAS") == 0) code = "\x1b[1m";
            else if (mispl_stricmp(style, "DIM") == 0) code = "\x1b[2m";
            else if (mispl_stricmp(style, "UNDERLINE") == 0 || mispl_stricmp(style, "SOULIGNE") == 0) code = "\x1b[4m";
            else if (mispl_stricmp(style, "REVERSE") == 0 || mispl_stricmp(style, "INVERSE") == 0) code = "\x1b[7m";
            else if (mispl_stricmp(style, "BLACK") == 0) code = "\x1b[30m";
            else if (mispl_stricmp(style, "RED") == 0 || mispl_stricmp(style, "ROUGE") == 0) code = "\x1b[31m";
            else if (mispl_stricmp(style, "GREEN") == 0 || mispl_stricmp(style, "VERT") == 0) code = "\x1b[32m";
            else if (mispl_stricmp(style, "YELLOW") == 0 || mispl_stricmp(style, "JAUNE") == 0) code = "\x1b[33m";
            else if (mispl_stricmp(style, "BLUE") == 0 || mispl_stricmp(style, "BLEU") == 0) code = "\x1b[34m";
            else if (mispl_stricmp(style, "MAGENTA") == 0) code = "\x1b[35m";
            else if (mispl_stricmp(style, "CYAN") == 0) code = "\x1b[36m";
            else if (mispl_stricmp(style, "WHITE") == 0 || mispl_stricmp(style, "BLANC") == 0) code = "\x1b[37m";
            else if (mispl_stricmp(style, "GRAY") == 0 || mispl_stricmp(style, "GREY") == 0) code = "\x1b[90m";
        }
        if (code) mbuf_append(&out, code);
        mbuf_append(&out, content);
        if (code) mbuf_append(&out, "\x1b[0m");
        free(padded);
    }
    if (newline) mbuf_putc(&out, '\n');
    if (out.len > 0) fwrite(out.data, 1, out.len, stdout);
    fflush(stdout);
    mbuf_free(&out);
    return mispl_bool(1);
}

static MisplValue* fn_pad(int32_t argc, MisplValue** argv, int mode) {
    if (argc < 2 || !argv[0]) return mispl_str("");
    const char* text = val_to_cstr(argv[0]);
    int64_t width = 0;
    if (!argv[1] || !val_to_int(argv[1], &width) || width < 0) return mispl_str(text);
    const char* fill = (argc >= 3 && argv[2] && argv[2]->kind != MISPL_UNKNOWN)
                       ? val_to_cstr(argv[2]) : " ";
    const char* align = mode == 0 ? "LEFT" : (mode == 1 ? "RIGHT" : "CENTER");
    char* padded = pad_text_alloc(text, width, align, fill);
    MisplValue* r = mispl_str(padded);
    free(padded);
    return r;
}

static char* wrap_text_alloc(const char* text, int64_t width) {
    if (width <= 0 || width > MISPL_MAX_TEXT_WIDTH) return file_dup_cstr(text);
    size_t max_width = (size_t)width;
    MisplBuf out;
    mbuf_init(&out);
    const char* p = text;
    while (*p) {
        const char* newline_pos = strchr(p, '\n');
        size_t para_len = newline_pos ? (size_t)(newline_pos - p) : strlen(p);
        size_t i = 0;
        size_t col = 0;
        while (i < para_len) {
            while (i < para_len && (p[i] == ' ' || p[i] == '\t')) i++;
            if (i >= para_len) break;
            size_t start = i;
            while (i < para_len && p[i] != ' ' && p[i] != '\t') i++;
            size_t word_len = i - start;
            if (col > 0 && col + 1 + word_len <= max_width) {
                mbuf_putc(&out, ' ');
                col++;
            } else if (col > 0 && col < max_width) {
                mbuf_putc(&out, '\n');
                col = 0;
            }
            size_t offset = 0;
            while (offset < word_len) {
                if (col >= max_width) {
                    mbuf_putc(&out, '\n');
                    col = 0;
                }
                size_t avail = max_width - col;
                size_t take = word_len - offset;
                if (take > avail) take = avail;
                mbuf_append_n(&out, p + start + offset, take);
                offset += take;
                col += take;
                if (offset < word_len) {
                    mbuf_putc(&out, '\n');
                    col = 0;
                }
            }
        }
        if (newline_pos) {
            mbuf_putc(&out, '\n');
            p = newline_pos + 1;
        } else {
            break;
        }
    }
    return mbuf_take(&out);
}

static MisplValue* fn_wrap_text(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_str("");
    const char* text = val_to_cstr(argv[0]);
    int64_t width = 0;
    if (!val_to_int(argv[1], &width) || width <= 0) return mispl_str(text);
    char* wrapped = wrap_text_alloc(text, width);
    MisplValue* r = mispl_str(wrapped);
    free(wrapped);
    return r;
}

static MisplValue* fn_repeat_text(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_str("");
    const char* text = val_to_cstr(argv[0]);
    int64_t count = 0;
    if (!val_to_int(argv[1], &count) || count <= 0 || !text[0]) return mispl_str("");
    size_t len = strlen(text);
    if ((size_t)count > MISPL_MAX_TEXT_WIDTH / len) return mispl_str("");
    MisplBuf out;
    mbuf_init(&out);
    for (int64_t i = 0; i < count; i++) mbuf_append_n(&out, text, len);
    return mbuf_to_value(&out);
}

static MisplValue* fn_rule(int32_t argc, MisplValue** argv) {
    int64_t width = 0;
    if (argc < 1 || !argv[0] || !val_to_int(argv[0], &width) || width <= 0) return mispl_str("");
    if (width > MISPL_MAX_TEXT_WIDTH) width = MISPL_MAX_TEXT_WIDTH;
    const char* fill = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                       ? val_to_cstr(argv[1]) : "-";
    if (!fill || !fill[0]) fill = "-";
    MisplBuf out;
    mbuf_init(&out);
    append_fill_n(&out, fill, (size_t)width);
    return mbuf_to_value(&out);
}

static MisplValue* fn_box(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("");
    const char* text = val_to_cstr(argv[0]);
    int64_t total_width = 0;
    int has_width = 0;
    if (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
        if (val_to_int(argv[1], &total_width)) has_width = 1;
    }
    if (!has_width || total_width < 4) {
        /* Largeur automatique : ligne la plus longue + encadrement "| " et " |". */
        int64_t max_len = 0;
        const char* p = text;
        while (*p) {
            const char* nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            if ((int64_t)len > max_len) max_len = (int64_t)len;
            if (!nl) break;
            p = nl + 1;
        }
        total_width = max_len + 4;
    }
    if (total_width > MISPL_MAX_TEXT_WIDTH) total_width = MISPL_MAX_TEXT_WIDTH;
    if (total_width < 4) total_width = 4;
    size_t inner = (size_t)total_width - 4;
    char* wrapped = wrap_text_alloc(text, (int64_t)inner);
    MisplBuf out;
    mbuf_init(&out);
    mbuf_putc(&out, '+');
    append_fill_n(&out, "-", inner + 2);
    mbuf_putc(&out, '+');
    mbuf_putc(&out, '\n');
    const char* p = wrapped;
    int first_line = 1;
    for (;;) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char* line = (char*)malloc(len + 1);
        if (!line) {
            fprintf(stderr, "MISPL runtime: out of memory\n");
            exit(1);
        }
        memcpy(line, p, len);
        line[len] = '\0';
        char* padded = pad_text_alloc(line, (int64_t)inner, "LEFT", " ");
        free(line);
        if (!first_line) mbuf_putc(&out, '\n');
        first_line = 0;
        mbuf_append(&out, "| ");
        mbuf_append(&out, padded);
        mbuf_append(&out, " |");
        free(padded);
        if (!nl) break;
        p = nl + 1;
    }
    mbuf_putc(&out, '\n');
    mbuf_putc(&out, '+');
    append_fill_n(&out, "-", inner + 2);
    mbuf_putc(&out, '+');
    free(wrapped);
    return mbuf_to_value(&out);
}

static MisplValue* fn_format_number(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("");
    double x = 0.0;
    if (!val_to_double(argv[0], &x)) return mispl_str("");
    int64_t decimals = 2;
    if (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
        if (!val_to_int(argv[1], &decimals)) decimals = 2;
    }
    if (decimals < 0) decimals = 0;
    if (decimals > 15) decimals = 15;
    char buf[512];
    snprintf(buf, sizeof(buf), "%.*f", (int)decimals, x);
    return mispl_str(buf);
}

static MisplValue* fn_read_line(int32_t argc, MisplValue** argv) {
    if (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) {
        fputs(val_to_cstr(argv[0]), stdout);
        fflush(stdout);
    }
    int at_eof = 0, io_error = 0;
    char* line = read_line_alloc(stdin, &at_eof, &io_error);
    if (io_error || at_eof || !line) {
        free(line);
        return mispl_unknown();
    }
    MisplValue* r = mispl_str(line);
    free(line);
    return r;
}

static MisplValue* fn_clear_screen(void) {
    fputs("\x1b[2J\x1b[H", stdout);
    fflush(stdout);
    return mispl_bool(1);
}

static MisplValue* fn_newline(void) {
    fputc('\n', stdout);
    fflush(stdout);
    return mispl_bool(1);
}

/* ============================================================================
 * Native collections and structured error built-ins
 * ============================================================================ */

static MisplValue* fn_len(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_int(0);
    if (argv[0]->kind == MISPL_ARRAY) return mispl_int((int64_t)as_array(argv[0])->len);
    if (argv[0]->kind == MISPL_DICT) return mispl_int((int64_t)as_dict(argv[0])->len);
    return mispl_int((int64_t)strlen(val_to_cstr(argv[0])));
}

static MisplValue* fn_type_of(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("UNKNOWN");
    switch (argv[0]->kind) {
        case MISPL_INT:    return mispl_str("INTEGER");
        case MISPL_FLOAT:  return mispl_str("FRACTIONAL");
        case MISPL_BOOL:   return mispl_str("LOGICAL");
        case MISPL_STRING: return mispl_str("STRING");
        case MISPL_OBJ:    return mispl_str("OBJECT");
        case MISPL_ARRAY:  return mispl_str("ARRAY");
        case MISPL_DICT:   return mispl_str("DICT");
        default:           return mispl_str("UNKNOWN");
    }
}

static MisplValue* fn_array_push(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    for (int32_t i = 1; i < argc; i++) array_push_raw(a, argv[i]);
    return mispl_int((int64_t)a->len);
}

static MisplValue* fn_array_pop(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    if (a->len == 0) return mispl_unknown();
    return a->items[--a->len];
}

static MisplValue* fn_array_get(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    return mispl_index(argv[0], argv[1]);
}

static MisplValue* fn_array_set(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_bool(0);
    int64_t idx = 0;
    if (!argv[1] || !val_to_int(argv[1], &idx)) return mispl_bool(0);
    MisplArray* a = as_array(argv[0]);
    if (idx < 0) idx += (int64_t)a->len;
    if (idx < 0) return mispl_bool(0);
    mispl_set_index(argv[0], mispl_int(idx), argv[2]);
    return mispl_bool(1);
}

static MisplValue* fn_array_insert(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_bool(0);
    MisplArray* a = as_array(argv[0]);
    int64_t idx = (int64_t)a->len;
    if (argv[1] && argv[1]->kind != MISPL_UNKNOWN && !val_to_int(argv[1], &idx)) return mispl_bool(0);
    if (idx < 0) idx += (int64_t)a->len;
    if (idx < 0) idx = 0;
    if ((size_t)idx > a->len) idx = (int64_t)a->len;
    array_reserve(a, a->len + 1);
    for (size_t i = a->len; i > (size_t)idx; i--) {
        a->items[i] = a->items[i - 1];
    }
    a->items[idx] = argv[2] ? argv[2] : mispl_unknown();
    a->len++;
    return mispl_bool(1);
}

static MisplValue* fn_array_remove_at(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    int64_t idx = 0;
    if (!argv[1] || !val_to_int(argv[1], &idx)) return mispl_unknown();
    if (idx < 0) idx += (int64_t)a->len;
    if (idx < 0 || (size_t)idx >= a->len) return mispl_unknown();
    MisplValue* removed = a->items[idx];
    for (size_t i = (size_t)idx + 1; i < a->len; i++) {
        a->items[i - 1] = a->items[i];
    }
    a->len--;
    return removed;
}

static MisplValue* fn_array_remove(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_bool(0);
    MisplArray* a = as_array(argv[0]);
    for (size_t i = 0; i < a->len; i++) {
        if (mispl_is_true(mispl_eq(a->items[i], argv[1]))) {
            for (size_t j = i + 1; j < a->len; j++) a->items[j - 1] = a->items[j];
            a->len--;
            return mispl_bool(1);
        }
    }
    return mispl_bool(0);
}

static MisplValue* fn_array_clear(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_bool(0);
    as_array(argv[0])->len = 0;
    return mispl_bool(1);
}

static MisplValue* fn_array_contains(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_bool(0);
    MisplArray* a = as_array(argv[0]);
    for (size_t i = 0; i < a->len; i++) {
        if (mispl_is_true(mispl_eq(a->items[i], argv[1]))) return mispl_bool(1);
    }
    return mispl_bool(0);
}

static MisplValue* fn_array_index_of(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_int(-1);
    MisplArray* a = as_array(argv[0]);
    for (size_t i = 0; i < a->len; i++) {
        if (mispl_is_true(mispl_eq(a->items[i], argv[1]))) return mispl_int((int64_t)i);
    }
    return mispl_int(-1);
}

static MisplValue* fn_array_slice(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    int64_t start = 0, end = (int64_t)a->len;
    if (!val_to_int(argv[1], &start)) return mispl_unknown();
    if (argc >= 3 && argv[2] && argv[2]->kind != MISPL_UNKNOWN && !val_to_int(argv[2], &end)) {
        return mispl_unknown();
    }
    if (start < 0) start += (int64_t)a->len;
    if (end < 0) end += (int64_t)a->len;
    if (start < 0) start = 0;
    if (end < 0) end = 0;
    if ((size_t)start > a->len) start = (int64_t)a->len;
    if ((size_t)end > a->len) end = (int64_t)a->len;
    if (end < start) end = start;
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    for (int64_t i = start; i < end; i++) array_push_raw(out, a->items[i]);
    return result;
}

static MisplValue* fn_array_reverse(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    for (size_t i = 0; i < a->len / 2; i++) {
        MisplValue* tmp = a->items[i];
        a->items[i] = a->items[a->len - 1 - i];
        a->items[a->len - 1 - i] = tmp;
    }
    return argv[0];
}

static MisplValue* fn_array_copy(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    MisplValue* copy = make_empty_array();
    MisplArray* out = as_array(copy);
    array_reserve(out, a->len);
    for (size_t i = 0; i < a->len; i++) array_push_raw(out, a->items[i]);
    return copy;
}

static int value_is_descending(MisplValue* v) {
    if (!v || v->kind == MISPL_UNKNOWN) return 0;
    if (v->kind == MISPL_BOOL) return v->v.i != 0;
    if (v->kind == MISPL_INT) return v->v.i < 0;
    if (v->kind == MISPL_FLOAT) return v->v.f < 0.0;
    if (v->kind == MISPL_STRING && v->v.s) {
        return mispl_stricmp(v->v.s, "DESC") == 0 ||
               mispl_stricmp(v->v.s, "DESCENDING") == 0 ||
               mispl_stricmp(v->v.s, "DECROISSANT") == 0 ||
               strcmp(v->v.s, "-") == 0;
    }
    return 0;
}

static int compare_values_for_sort(MisplValue* a, MisplValue* b) {
    int comparable = 0;
    int c = mispl_compare(a, b, &comparable);
    if (comparable) return c;
    return strcmp(val_to_cstr(a), val_to_cstr(b));
}

static MisplValue* fn_array_sort(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(argv[0]);
    int desc = argc >= 2 && value_is_descending(argv[1]);
    for (size_t i = 1; i < a->len; i++) {
        MisplValue* key = a->items[i];
        size_t j = i;
        while (j > 0) {
            int c = compare_values_for_sort(a->items[j - 1], key);
            if (desc ? (c >= 0) : (c <= 0)) break;
            a->items[j] = a->items[j - 1];
            j--;
        }
        a->items[j] = key;
    }
    return argv[0];
}

static MisplValue* fn_array_join(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_ARRAY) return mispl_str("");
    MisplArray* a = as_array(argv[0]);
    const char* sep = (argc >= 2 && argv[1]) ? val_to_cstr(argv[1]) : ",";
    MisplBuf out;
    mbuf_init(&out);
    for (size_t i = 0; i < a->len; i++) {
        if (i > 0) mbuf_append(&out, sep);
        mbuf_append(&out, val_to_cstr(a->items[i]));
    }
    return mbuf_to_value(&out);
}

static MisplValue* fn_array_from_text(int32_t argc, MisplValue** argv) {
    const char* text = (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) ? val_to_cstr(argv[0]) : "";
    const char* sep = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) ? val_to_cstr(argv[1]) : ",";
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    if (!text[0]) return result;
    size_t sep_len = strlen(sep);
    if (sep_len == 0) {
        array_push_raw(out, mispl_str(text));
        return result;
    }
    const char* start = text;
    const char* p = text;
    while (1) {
        const char* found = strstr(p, sep);
        if (!found || found == p) {
            if (found) {
                /* Séparateur au début ou consécutif : élément vide. */
            }
        }
        if (!found) {
            array_push_raw(out, mispl_str(start));
            break;
        }
        char* piece = mispl_strndup(start, (size_t)(found - start));
        array_push_raw(out, mispl_str(piece));
        start = found + sep_len;
        p = start;
    }
    return result;
}

static MisplValue* fn_dict_get(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_DICT || !argv[1]) {
        return (argc >= 3 && argv[2]) ? argv[2] : mispl_unknown();
    }
    MisplDict* d = as_dict(argv[0]);
    int idx = dict_find(d, val_to_cstr(argv[1]));
    if (idx >= 0) return d->values[idx];
    return (argc >= 3 && argv[2]) ? argv[2] : mispl_unknown();
}

static MisplValue* fn_dict_set(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || argv[0]->kind != MISPL_DICT || !argv[1]) return mispl_bool(0);
    dict_set_raw(as_dict(argv[0]), val_to_cstr(argv[1]), argv[2]);
    return mispl_bool(1);
}

static MisplValue* fn_dict_has(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_DICT || !argv[1]) return mispl_bool(0);
    return mispl_bool(dict_find(as_dict(argv[0]), val_to_cstr(argv[1])) >= 0 ? 1 : 0);
}

static MisplValue* fn_dict_remove(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_DICT || !argv[1]) return mispl_bool(0);
    MisplDict* d = as_dict(argv[0]);
    int idx = dict_find(d, val_to_cstr(argv[1]));
    if (idx < 0) return mispl_bool(0);
    for (size_t i = (size_t)idx + 1; i < d->len; i++) {
        d->keys[i - 1] = d->keys[i];
        d->values[i - 1] = d->values[i];
    }
    d->len--;
    return mispl_bool(1);
}

static MisplValue* fn_dict_clear(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_DICT) return mispl_bool(0);
    as_dict(argv[0])->len = 0;
    return mispl_bool(1);
}

static MisplValue* fn_dict_keys(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_DICT) return mispl_unknown();
    MisplDict* d = as_dict(argv[0]);
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    for (size_t i = 0; i < d->len; i++) array_push_raw(out, mispl_str(d->keys[i]));
    return result;
}

static MisplValue* fn_dict_values(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_DICT) return mispl_unknown();
    MisplDict* d = as_dict(argv[0]);
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    for (size_t i = 0; i < d->len; i++) array_push_raw(out, d->values[i]);
    return result;
}

static MisplValue* fn_throw_builtin(int32_t argc, MisplValue** argv) {
    return mispl_throw((argc >= 1 && argv[0]) ? argv[0] : mispl_unknown());
}

static MisplValue* fn_fail_builtin(int32_t argc, MisplValue** argv) {
    const char* msg = (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN)
                      ? val_to_cstr(argv[0]) : "Erreur";
    const char* code = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                       ? val_to_cstr(argv[1]) : "ERROR";
    error_set_fields(msg, code, "Error", (argc >= 1 && argv[0]) ? argv[0] : mispl_unknown());
    return mispl_unknown();
}

static MisplValue* fn_assert_builtin(int32_t argc, MisplValue** argv) {
    if (argc >= 1 && mispl_is_true(argv[0])) return mispl_bool(1);
    const char* msg = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                      ? val_to_cstr(argv[1]) : "Assertion echouee";
    error_set_fields(msg, "ASSERT", "AssertionError",
                     (argc >= 2 && argv[1]) ? argv[1] : mispl_unknown());
    return mispl_bool(0);
}

static MisplValue* error_info_snapshot(void) {
    if (g_error_state.active) {
        MisplValue* info = make_empty_dict();
        MisplDict* d = as_dict(info);
        dict_set_raw(d, "Message", mispl_str(g_error_state.message));
        dict_set_raw(d, "Code", mispl_str(g_error_state.code));
        dict_set_raw(d, "Type", mispl_str(g_error_state.type));
        dict_set_raw(d, "Value", g_error_state.value ? g_error_state.value : mispl_unknown());
        return info;
    }
    if (g_last_error_captured) return g_last_error_captured;
    return make_empty_dict();
}

static MisplValue* fn_error_info(int32_t argc, MisplValue** argv) {
    if (argc >= 1 && argv[0] && argv[0]->kind == MISPL_DICT) return argv[0];
    return error_info_snapshot();
}

static MisplValue* fn_error_field(int32_t argc, MisplValue** argv, const char* field) {
    MisplValue* info = (argc >= 1 && argv[0] && argv[0]->kind == MISPL_DICT)
                       ? argv[0] : error_info_snapshot();
    if (info && info->kind == MISPL_DICT) {
        MisplDict* d = as_dict(info);
        int idx = dict_find(d, field);
        if (idx >= 0) return d->values[idx];
    }
    return mispl_str("");
}

static MisplValue* fn_has_error(void) {
    return mispl_bool(g_error_state.active ? 1 : 0);
}

static MisplValue* fn_clear_structured_error(void) {
    mispl_clear_error();
    return mispl_bool(1);
}

/* ============================================================================
 * Built-in MISPL standard library functions
 * ============================================================================ */

static const char* get_sep(MisplValue* v) {
    if (!v || v->kind == MISPL_UNKNOWN) return ",";
    const char* s = val_to_cstr(v);
    return (s && s[0]) ? s : ",";
}

static MisplValue* fn_lookup(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_int(0);
    if (argv[0]->kind == MISPL_UNKNOWN || argv[1]->kind == MISPL_UNKNOWN) return mispl_int(0);
    const char* needle = val_to_cstr(argv[0]);
    const char* list = val_to_cstr(argv[1]);
    const char* sep = (argc >= 3) ? get_sep(argv[2]) : ",";
    size_t slen = strlen(sep);

    int64_t idx = 1;
    const char* p = list;
    for (;;) {
        const char* next = strstr(p, sep);
        size_t part_len = next ? (size_t)(next - p) : strlen(p);
        char* part = mispl_strndup(p, part_len);
        if (mispl_stricmp(part, needle) == 0) {
            return mispl_int(idx);
        }
        if (!next) break;
        p = next + slen;
        idx++;
    }
    return mispl_int(0);
}

static MisplValue* fn_entry(int32_t argc, MisplValue** argv) {
    if (argc < 2) return mispl_unknown();
    int64_t target = 0;
    if (!val_to_int(argv[0], &target) || target < 1) return mispl_unknown();
    if (!argv[1] || argv[1]->kind == MISPL_UNKNOWN) return mispl_unknown();
    const char* list = val_to_cstr(argv[1]);
    const char* sep = (argc >= 3) ? get_sep(argv[2]) : ",";
    size_t slen = strlen(sep);

    int64_t idx = 1;
    const char* p = list;
    for (;;) {
        const char* next = strstr(p, sep);
        size_t part_len = next ? (size_t)(next - p) : strlen(p);
        if (idx == target) {
            return mispl_str(mispl_strndup(p, part_len));
        }
        if (!next) break;
        p = next + slen;
        idx++;
    }
    return mispl_unknown();
}

static MisplValue* fn_numentries(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_int(0);
    const char* list = val_to_cstr(argv[0]);
    if (!list[0]) return mispl_int(0);
    const char* sep = (argc >= 2) ? get_sep(argv[1]) : ",";
    size_t slen = strlen(sep);
    int64_t count = 1;
    const char* p = list;
    while ((p = strstr(p, sep)) != NULL) {
        count++;
        p += slen;
    }
    return mispl_int(count);
}

static MisplValue* fn_removeentry(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_str("");
    const char* list = val_to_cstr(argv[0]);
    const char* sep = get_sep(argv[1]);
    size_t slen = strlen(sep);
    int64_t start = 1, count = 1;
    val_to_int(argv[2], &start);
    if (argc >= 4) val_to_int(argv[3], &count);

    size_t cap = strlen(list) + 1;
    char* out = (char*)mispl_malloc(cap);
    out[0] = '\0';
    int first = 1;
    int64_t idx = 1;
    const char* p = list;
    for (;;) {
        const char* next = strstr(p, sep);
        size_t part_len = next ? (size_t)(next - p) : strlen(p);
        if (idx < start || idx >= start + count) {
            if (!first) strcat(out, sep);
            strncat(out, p, part_len);
            first = 0;
        }
        if (!next) break;
        p = next + slen;
        idx++;
    }
    return mispl_str(out);
}

static MisplValue* fn_substr(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_str("");
    const char* s = val_to_cstr(argv[0]);
    int64_t slen = (int64_t)strlen(s);
    int64_t start = 1;
    if (!val_to_int(argv[1], &start)) return mispl_str("");
    if (start < 1) start = 1;
    int64_t idx0 = start - 1;
    if (idx0 >= slen) return mispl_str("");
    int64_t len = slen - idx0;
    if (argc >= 3 && argv[2] && argv[2]->kind != MISPL_UNKNOWN) {
        int64_t req = 0;
        if (val_to_int(argv[2], &req)) {
            if (req <= 0) return mispl_str("");
            if (req < len) len = req;
        }
    }
    return mispl_str(mispl_strndup(s + idx0, (size_t)len));
}

static MisplValue* fn_index(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_int(0);
    const char* hay = val_to_cstr(argv[0]);
    const char* needle = val_to_cstr(argv[1]);
    if (!needle[0]) return mispl_int(0);
    const char* found = strstr(hay, needle);
    if (!found) return mispl_int(0);
    return mispl_int((int64_t)(found - hay) + 1);
}

static MisplValue* fn_replace(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_str("");
    const char* src = val_to_cstr(argv[0]);
    const char* old = val_to_cstr(argv[1]);
    const char* rep = val_to_cstr(argv[2]);
    size_t old_len = strlen(old);
    if (old_len == 0) return mispl_str(src);
    size_t rep_len = strlen(rep);

    size_t count = 0;
    const char* p = src;
    while ((p = strstr(p, old)) != NULL) {
        count++;
        p += old_len;
    }
    size_t new_len = strlen(src) + count * (rep_len > old_len ? rep_len - old_len : 0) + 1;
    char* out = (char*)mispl_malloc(new_len);
    char* dst = out;
    p = src;
    const char* match;
    while ((match = strstr(p, old)) != NULL) {
        size_t chunk = (size_t)(match - p);
        memcpy(dst, p, chunk);
        dst += chunk;
        memcpy(dst, rep, rep_len);
        dst += rep_len;
        p = match + old_len;
    }
    strcpy(dst, p);
    return mispl_str(out);
}

static MisplValue* fn_trim(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_str("");
    const char* s = val_to_cstr(argv[0]);
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) len--;
    return mispl_str(mispl_strndup(s, len));
}

static MisplValue* fn_chr(int32_t argc, MisplValue** argv) {
    if (argc < 1) return mispl_str("");
    int64_t code = 0;
    if (!val_to_int(argv[0], &code)) return mispl_str("");
    char buf[2];
    buf[0] = (char)(code & 0xFF);
    buf[1] = '\0';
    return mispl_str(buf);
}

static MisplValue* fn_upper(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("");
    const char* s = val_to_cstr(argv[0]);
    size_t len = strlen(s);
    char* out = (char*)mispl_malloc(len + 1);
    for (size_t i = 0; i < len; i++) out[i] = (char)toupper((unsigned char)s[i]);
    out[len] = '\0';
    return mispl_str(out);
}

static MisplValue* fn_lower(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("");
    const char* s = val_to_cstr(argv[0]);
    size_t len = strlen(s);
    char* out = (char*)mispl_malloc(len + 1);
    for (size_t i = 0; i < len; i++) out[i] = (char)tolower((unsigned char)s[i]);
    out[len] = '\0';
    return mispl_str(out);
}

static MisplValue* fn_date_format(int32_t argc, MisplValue** argv) {
    time_t t = time(NULL);
    if (argc >= 1 && argv[0]) {
        int64_t ts = 0;
        if (val_to_int(argv[0], &ts) && ts > 0) {
            t = (time_t)ts;
        }
    }
    const char* fmt = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                      ? val_to_cstr(argv[1])
                      : "%Y-%m-%d";
    struct tm* tm_info = localtime(&t);
    char buf[256];
    if (!tm_info || strftime(buf, sizeof(buf), fmt, tm_info) == 0) {
        return mispl_str("");
    }
    return mispl_str(buf);
}

MisplValue* mispl_call_builtin(const char* name, int32_t argc, MisplValue** argv) {
    if (!name) return mispl_unknown();

    if (mispl_stricmp(name, "LOOKUP") == 0)             return fn_lookup(argc, argv);
    if (mispl_stricmp(name, "ENTRY") == 0)              return fn_entry(argc, argv);
    if (mispl_stricmp(name, "NUMENTRIES") == 0)         return fn_numentries(argc, argv);
    if (mispl_stricmp(name, "REMOVEENTRY") == 0)        return fn_removeentry(argc, argv);
    if (mispl_stricmp(name, "IFKNOWNSTRING") == 0)      return (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) ? mispl_str(val_to_cstr(argv[0])) : mispl_str("");
    if (mispl_stricmp(name, "CHR") == 0)                return fn_chr(argc, argv);
    if (mispl_stricmp(name, "SUBSTR") == 0)             return fn_substr(argc, argv);
    if (mispl_stricmp(name, "INDEX") == 0)              return fn_index(argc, argv);
    if (mispl_stricmp(name, "REPLACE") == 0)            return fn_replace(argc, argv);
    if (mispl_stricmp(name, "TRIM") == 0)               return fn_trim(argc, argv);
    if (mispl_stricmp(name, "UPPER") == 0)              return fn_upper(argc, argv);
    if (mispl_stricmp(name, "LOWER") == 0)              return fn_lower(argc, argv);
    if (mispl_stricmp(name, "LEN") == 0)                return fn_len(argc, argv);
    if (mispl_stricmp(name, "TYPEOF") == 0)             return fn_type_of(argc, argv);
    if (mispl_stricmp(name, "MESSAGE") == 0)            return fn_message(argc, argv, 1);
    if (mispl_stricmp(name, "PRINT") == 0)              return fn_message(argc, argv, 0);
    if (mispl_stricmp(name, "STRINGTOINTEGER") == 0) {
        int64_t x = 0;
        return (argc >= 1 && val_to_int(argv[0], &x)) ? mispl_int(x) : mispl_unknown();
    }
    if (mispl_stricmp(name, "STRINGTOFRACTIONAL") == 0) {
        double d = 0.0;
        return (argc >= 1 && val_to_double(argv[0], &d)) ? mispl_float(d) : mispl_unknown();
    }
    if (mispl_stricmp(name, "INTEGERTOSTRING") == 0 ||
        mispl_stricmp(name, "TOSTRING") == 0) {
        return (argc >= 1) ? mispl_str(val_to_cstr(argv[0])) : mispl_str("");
    }
    if (mispl_stricmp(name, "FRACTIONALTOSTRING") == 0) {
        double d = 0.0;
        if (argc < 1 || !val_to_double(argv[0], &d)) return mispl_str("");
        char buf[128];
        snprintf(buf, sizeof(buf), "%.2f", d);
        return mispl_str(buf);
    }
    if (mispl_stricmp(name, "TODAY") == 0 || mispl_stricmp(name, "NOW") == 0) {
        return mispl_int((int64_t)time(NULL));
    }
    if (mispl_stricmp(name, "DATETOSTRING") == 0 ||
        mispl_stricmp(name, "DATETIMETOSTRING") == 0) {
        return fn_date_format(argc, argv);
    }
    if (mispl_stricmp(name, "DATETIMETODATE") == 0) {
        return (argc >= 1 && argv[0]) ? argv[0] : mispl_unknown();
    }
    if (mispl_stricmp(name, "ENUMERATEDTOSTRING") == 0) {
        return (argc >= 2 && argv[1]) ? mispl_str(val_to_cstr(argv[1])) : mispl_unknown();
    }
    if (mispl_stricmp(name, "CURRENTUSER") == 0) {
        MisplValue* u = mispl_ctx_get("CurrentUser");
        return u ? u : mispl_str("mispl-user");
    }
    if (mispl_stricmp(name, "GETSITEATTRIBUTE") == 0) {
        if (argc >= 3) {
            MisplValue* a = mispl_ctx_get(val_to_cstr(argv[2]));
            if (a) return a;
        }
        return mispl_unknown();
    }
    if (mispl_stricmp(name, "STRINGTODATE") == 0) {
        return (argc >= 1 && argv[0]) ? argv[0] : mispl_unknown();
    }

    /* ---- Math library ------------------------------------------------ */
    if (mispl_stricmp(name, "ABS") == 0)                return fn_abs(argc, argv);
    if (mispl_stricmp(name, "SIGN") == 0)               return fn_sign(argc, argv);
    if (mispl_stricmp(name, "MIN") == 0)                return fn_minmax(argc, argv, 0);
    if (mispl_stricmp(name, "MAX") == 0)                return fn_minmax(argc, argv, 1);
    if (mispl_stricmp(name, "CLAMP") == 0)              return fn_clamp(argc, argv);
    if (mispl_stricmp(name, "SQRT") == 0)               return fn_sqrt(argc, argv, 0);
    if (mispl_stricmp(name, "CBRT") == 0)               return fn_sqrt(argc, argv, 1);
    if (mispl_stricmp(name, "POW") == 0)                return fn_pow(argc, argv);
    if (mispl_stricmp(name, "EXP") == 0)                return fn_exp(argc, argv);
    if (mispl_stricmp(name, "LOG") == 0)                return fn_log(argc, argv, 0);
    if (mispl_stricmp(name, "LOG10") == 0)              return fn_log(argc, argv, 1);
    if (mispl_stricmp(name, "LOG2") == 0)               return fn_log(argc, argv, 2);
    if (mispl_stricmp(name, "SIN") == 0)                return fn_trig(argc, argv, 0);
    if (mispl_stricmp(name, "COS") == 0)                return fn_trig(argc, argv, 1);
    if (mispl_stricmp(name, "TAN") == 0)                return fn_trig(argc, argv, 2);
    if (mispl_stricmp(name, "ASIN") == 0)               return fn_trig(argc, argv, 3);
    if (mispl_stricmp(name, "ACOS") == 0)               return fn_trig(argc, argv, 4);
    if (mispl_stricmp(name, "ATAN") == 0)               return fn_trig(argc, argv, 5);
    if (mispl_stricmp(name, "SINH") == 0)               return fn_trig(argc, argv, 6);
    if (mispl_stricmp(name, "COSH") == 0)               return fn_trig(argc, argv, 7);
    if (mispl_stricmp(name, "TANH") == 0)               return fn_trig(argc, argv, 8);
    if (mispl_stricmp(name, "ASINH") == 0)              return fn_trig(argc, argv, 9);
    if (mispl_stricmp(name, "ACOSH") == 0)              return fn_trig(argc, argv, 10);
    if (mispl_stricmp(name, "ATANH") == 0)              return fn_trig(argc, argv, 11);
    if (mispl_stricmp(name, "ATAN2") == 0)              return fn_atan2(argc, argv);
    if (mispl_stricmp(name, "HYPOT") == 0)              return fn_hypot(argc, argv);
    if (mispl_stricmp(name, "DEGREES") == 0)            return fn_degrees(argc, argv, 0);
    if (mispl_stricmp(name, "RADIANS") == 0)            return fn_degrees(argc, argv, 1);
    if (mispl_stricmp(name, "FLOOR") == 0)              return fn_rounding(argc, argv, 0);
    if (mispl_stricmp(name, "CEIL") == 0)               return fn_rounding(argc, argv, 1);
    if (mispl_stricmp(name, "TRUNC") == 0)              return fn_rounding(argc, argv, 2);
    if (mispl_stricmp(name, "ROUND") == 0)              return fn_round(argc, argv);
    if (mispl_stricmp(name, "FRAC") == 0)               return fn_frac(argc, argv);
    if (mispl_stricmp(name, "MOD") == 0)                return fn_mod(argc, argv);
    if (mispl_stricmp(name, "PI") == 0)                 return mispl_float(3.14159265358979323846);
    if (mispl_stricmp(name, "E") == 0)                  return mispl_float(2.71828182845904523536);
    if (mispl_stricmp(name, "FACTORIAL") == 0)          return fn_factorial(argc, argv);
    if (mispl_stricmp(name, "GCD") == 0)                return fn_gcd(argc, argv);
    if (mispl_stricmp(name, "LCM") == 0)                return fn_lcm(argc, argv);
    if (mispl_stricmp(name, "ISFINITE") == 0)           return fn_is_finite(argc, argv);

    /* ---- File system I/O --------------------------------------------- */
    if (mispl_stricmp(name, "FILEOPEN") == 0)           return fn_file_open(argc, argv);
    if (mispl_stricmp(name, "FILECLOSE") == 0)          return fn_file_close(argc, argv);
    if (mispl_stricmp(name, "FILECLOSEALL") == 0)       return fn_file_close_all(argc, argv);
    if (mispl_stricmp(name, "FILEREAD") == 0)           return fn_file_read(argc, argv);
    if (mispl_stricmp(name, "FILEREADLINE") == 0)       return fn_file_read_line(argc, argv);
    if (mispl_stricmp(name, "FILEEOF") == 0)            return fn_file_eof(argc, argv);
    if (mispl_stricmp(name, "FILEREADALL") == 0)        return fn_file_read_all(argc, argv);
    if (mispl_stricmp(name, "FILEWRITE") == 0)          return fn_file_write(argc, argv, 0);
    if (mispl_stricmp(name, "FILEWRITELINE") == 0)      return fn_file_write(argc, argv, 1);
    if (mispl_stricmp(name, "FILEWRITEALL") == 0)       return fn_file_write_all(argc, argv, 0);
    if (mispl_stricmp(name, "FILEAPPENDALL") == 0)      return fn_file_write_all(argc, argv, 1);
    if (mispl_stricmp(name, "FILEEXISTS") == 0)         return fn_file_exists(argc, argv, 0);
    if (mispl_stricmp(name, "FILEISFILE") == 0)         return fn_file_exists(argc, argv, 1);
    if (mispl_stricmp(name, "FILEISDIRECTORY") == 0)    return fn_file_exists(argc, argv, 2);
    if (mispl_stricmp(name, "FILESIZE") == 0)           return fn_file_size(argc, argv);
    if (mispl_stricmp(name, "FILEDELETE") == 0)         return fn_file_delete(argc, argv);
    if (mispl_stricmp(name, "FILERENAME") == 0)         return fn_file_rename(argc, argv);
    if (mispl_stricmp(name, "FILECOPY") == 0)           return fn_file_copy(argc, argv);
    if (mispl_stricmp(name, "FILEMOVE") == 0)           return fn_file_move(argc, argv);
    if (mispl_stricmp(name, "FILEMKDIR") == 0)          return fn_file_mkdir(argc, argv);
    if (mispl_stricmp(name, "FILEMKDIRS") == 0)         return fn_file_mkdirs(argc, argv);
    if (mispl_stricmp(name, "FILERMDIR") == 0)          return fn_file_rmdir(argc, argv);
    if (mispl_stricmp(name, "FILELIST") == 0)           return fn_file_list(argc, argv);
    if (mispl_stricmp(name, "FILESEEK") == 0)           return fn_file_seek(argc, argv, 0);
    if (mispl_stricmp(name, "FILEREWIND") == 0)         return fn_file_seek(argc, argv, 1);
    if (mispl_stricmp(name, "FILETELL") == 0)           return fn_file_seek(argc, argv, 2);
    if (mispl_stricmp(name, "FILEFLUSH") == 0)          return fn_file_seek(argc, argv, 3);
    if (mispl_stricmp(name, "FILEPATHJOIN") == 0)       return fn_file_path(argc, argv, 0);
    if (mispl_stricmp(name, "FILEPATHNAME") == 0)       return fn_file_path(argc, argv, 1);
    if (mispl_stricmp(name, "FILEPATHDIR") == 0)        return fn_file_path(argc, argv, 2);
    if (mispl_stricmp(name, "FILEPATHEXT") == 0)        return fn_file_path(argc, argv, 3);
    if (mispl_stricmp(name, "FILELASTERROR") == 0 ||
        mispl_stricmp(name, "LASTERROR") == 0)          return mispl_str(g_last_error);

    /* ---- Console layout and text formatting -------------------------- */
    if (mispl_stricmp(name, "PADLEFT") == 0)            return fn_pad(argc, argv, 1);
    if (mispl_stricmp(name, "PADRIGHT") == 0)           return fn_pad(argc, argv, 0);
    if (mispl_stricmp(name, "CENTER") == 0 ||
        mispl_stricmp(name, "CENTERTEXT") == 0 ||
        mispl_stricmp(name, "CENTER_TEXT") == 0)        return fn_pad(argc, argv, 2);
    if (mispl_stricmp(name, "WRAPTEXT") == 0 ||
        mispl_stricmp(name, "WRAP_TEXT") == 0)          return fn_wrap_text(argc, argv);
    if (mispl_stricmp(name, "REPEAT") == 0 ||
        mispl_stricmp(name, "REPEATTEXT") == 0)         return fn_repeat_text(argc, argv);
    if (mispl_stricmp(name, "RULE") == 0)               return fn_rule(argc, argv);
    if (mispl_stricmp(name, "BOX") == 0)                return fn_box(argc, argv);
    if (mispl_stricmp(name, "FORMATNUMBER") == 0)       return fn_format_number(argc, argv);
    if (mispl_stricmp(name, "NEWLINE") == 0)            return fn_newline();
    if (mispl_stricmp(name, "CLEARSCREEN") == 0)        return fn_clear_screen();
    if (mispl_stricmp(name, "READLINE") == 0)           return fn_read_line(argc, argv);

    /* ---- Native arrays ----------------------------------------------- */
    if (mispl_stricmp(name, "ARRAY") == 0 ||
        mispl_stricmp(name, "ARRAYNEW") == 0 ||
        mispl_stricmp(name, "NEWARRAY") == 0 ||
        mispl_stricmp(name, "MAKEARRAY") == 0)          return mispl_make_array(argc, argv);
    if (mispl_stricmp(name, "ARRAYPUSH") == 0 ||
        mispl_stricmp(name, "ARRAYAPPEND") == 0 ||
        mispl_stricmp(name, "PUSH") == 0)               return fn_array_push(argc, argv);
    if (mispl_stricmp(name, "ARRAYPOP") == 0 ||
        mispl_stricmp(name, "POP") == 0)                return fn_array_pop(argc, argv);
    if (mispl_stricmp(name, "ARRAYGET") == 0)           return fn_array_get(argc, argv);
    if (mispl_stricmp(name, "ARRAYSET") == 0)           return fn_array_set(argc, argv);
    if (mispl_stricmp(name, "ARRAYINSERT") == 0 ||
        mispl_stricmp(name, "ARRAYINSERTAT") == 0)      return fn_array_insert(argc, argv);
    if (mispl_stricmp(name, "ARRAYREMOVEAT") == 0)      return fn_array_remove_at(argc, argv);
    if (mispl_stricmp(name, "ARRAYREMOVE") == 0)        return fn_array_remove(argc, argv);
    if (mispl_stricmp(name, "ARRAYCLEAR") == 0)         return fn_array_clear(argc, argv);
    if (mispl_stricmp(name, "ARRAYCONTAINS") == 0)      return fn_array_contains(argc, argv);
    if (mispl_stricmp(name, "ARRAYINDEXOF") == 0)       return fn_array_index_of(argc, argv);
    if (mispl_stricmp(name, "ARRAYSLICE") == 0)         return fn_array_slice(argc, argv);
    if (mispl_stricmp(name, "ARRAYREVERSE") == 0)       return fn_array_reverse(argc, argv);
    if (mispl_stricmp(name, "ARRAYSORT") == 0)          return fn_array_sort(argc, argv);
    if (mispl_stricmp(name, "ARRAYCOPY") == 0)          return fn_array_copy(argc, argv);
    if (mispl_stricmp(name, "ARRAYJOIN") == 0 ||
        mispl_stricmp(name, "JOIN") == 0)               return fn_array_join(argc, argv);
    if (mispl_stricmp(name, "ARRAYFROMTEXT") == 0 ||
        mispl_stricmp(name, "SPLIT") == 0)              return fn_array_from_text(argc, argv);
    if (mispl_stricmp(name, "ARRAYLEN") == 0 ||
        mispl_stricmp(name, "ARRAYSIZE") == 0)          return fn_len(argc, argv);
    if (mispl_stricmp(name, "ISARRAY") == 0) {
        return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_ARRAY ? 1 : 0);
    }

    /* ---- Native dictionaries ----------------------------------------- */
    if (mispl_stricmp(name, "DICT") == 0 ||
        mispl_stricmp(name, "DICTNEW") == 0 ||
        mispl_stricmp(name, "NEWDICT") == 0 ||
        mispl_stricmp(name, "MAP") == 0 ||
        mispl_stricmp(name, "MAPNEW") == 0)             return mispl_make_dict(argc, argv);
    if (mispl_stricmp(name, "DICTGET") == 0 ||
        mispl_stricmp(name, "MAPGET") == 0)             return fn_dict_get(argc, argv);
    if (mispl_stricmp(name, "DICTSET") == 0 ||
        mispl_stricmp(name, "MAPSET") == 0)             return fn_dict_set(argc, argv);
    if (mispl_stricmp(name, "DICTHAS") == 0 ||
        mispl_stricmp(name, "DICTCONTAINS") == 0 ||
        mispl_stricmp(name, "MAPHAS") == 0)             return fn_dict_has(argc, argv);
    if (mispl_stricmp(name, "DICTREMOVE") == 0 ||
        mispl_stricmp(name, "MAPREMOVE") == 0)          return fn_dict_remove(argc, argv);
    if (mispl_stricmp(name, "DICTCLEAR") == 0 ||
        mispl_stricmp(name, "MAPCLEAR") == 0)           return fn_dict_clear(argc, argv);
    if (mispl_stricmp(name, "DICTKEYS") == 0 ||
        mispl_stricmp(name, "MAPKEYS") == 0)            return fn_dict_keys(argc, argv);
    if (mispl_stricmp(name, "DICTVALUES") == 0 ||
        mispl_stricmp(name, "MAPVALUES") == 0)          return fn_dict_values(argc, argv);
    if (mispl_stricmp(name, "DICTLEN") == 0 ||
        mispl_stricmp(name, "DICTSIZE") == 0 ||
        mispl_stricmp(name, "MAPSIZE") == 0)            return fn_len(argc, argv);
    if (mispl_stricmp(name, "ISDICT") == 0 ||
        mispl_stricmp(name, "ISMAP") == 0) {
        return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_DICT ? 1 : 0);
    }

    /* ---- Structured errors ------------------------------------------- */
    if (mispl_stricmp(name, "THROW") == 0 ||
        mispl_stricmp(name, "THROWERROR") == 0 ||
        mispl_stricmp(name, "RAISE") == 0)              return fn_throw_builtin(argc, argv);
    if (mispl_stricmp(name, "ERROR") == 0 ||
        mispl_stricmp(name, "FAIL") == 0)               return fn_fail_builtin(argc, argv);
    if (mispl_stricmp(name, "ASSERT") == 0)             return fn_assert_builtin(argc, argv);
    if (mispl_stricmp(name, "ERRORINFO") == 0)          return fn_error_info(argc, argv);
    if (mispl_stricmp(name, "ERRORMESSAGE") == 0)       return fn_error_field(argc, argv, "Message");
    if (mispl_stricmp(name, "ERRORCODE") == 0)          return fn_error_field(argc, argv, "Code");
    if (mispl_stricmp(name, "ERRORTYPE") == 0)          return fn_error_field(argc, argv, "Type");
    if (mispl_stricmp(name, "ERRORVALUE") == 0)         return fn_error_field(argc, argv, "Value");
    if (mispl_stricmp(name, "HASERROR") == 0)           return fn_has_error();
    if (mispl_stricmp(name, "CLEARERROR") == 0)         return fn_clear_structured_error();

    /* Fallback: allow overriding any external function via --ctx funcName=val */
    MisplValue* override = mispl_ctx_get(name);
    if (override) return override;
    return mispl_unknown();
}

/* ============================================================================
 * Native executable entry point
 * ============================================================================ */

static void print_value(MisplValue* v) {
    if (!v || v->kind == MISPL_UNKNOWN) return;
    switch (v->kind) {
        case MISPL_INT:    printf("%lld\n", (long long)v->v.i); break;
        case MISPL_FLOAT:  printf("%.15g\n", v->v.f); break;
        case MISPL_BOOL:   printf("%s\n", v->v.i ? "TRUE" : "FALSE"); break;
        case MISPL_STRING:
        case MISPL_OBJ:    printf("%s\n", v->v.s ? v->v.s : ""); break;
        default:           break;
    }
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ctx") == 0 && i + 1 < argc) {
            const char* kv = argv[++i];
            const char* eq = strchr(kv, '=');
            if (eq) {
                char* key = mispl_strndup(kv, (size_t)(eq - kv));
                mispl_ctx_set(key, parse_ctx_value(eq + 1));
            }
        }
    }

    MisplValue* result = mispl_main();
    if (mispl_error_active()) mispl_fatal_error();
    print_value(result);
    mispl_runtime_cleanup();
    return 0;
}
