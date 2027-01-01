#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ============================================================================
 * MISPL dynamic value representation (passed as opaque ptr in LLVM 18 IR)
 * ============================================================================ */

typedef enum {
    MISPL_UNKNOWN = 0,
    MISPL_INT     = 1,
    MISPL_FLOAT   = 2,
    MISPL_BOOL    = 3,
    MISPL_STRING  = 4,
    MISPL_OBJ     = 5
} MisplKind;

typedef struct {
    int32_t kind;
    union {
        int64_t i;
        double  f;
        char*   s;
    } v;
} MisplValue;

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

static void mispl_runtime_cleanup(void) {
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
    return "";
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
    (void)target;
    if (!key) return mispl_unknown();
    /* Enum indexing like MailPriority["High"] -> "High" */
    if (key->kind == MISPL_STRING) return key;
    return mispl_str(val_to_cstr(key));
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
    if (mispl_stricmp(name, "LEN") == 0)                return mispl_int((argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) ? (int64_t)strlen(val_to_cstr(argv[0])) : 0);
    if (mispl_stricmp(name, "MESSAGE") == 0) {
        if (argc >= 1) printf("%s\n", val_to_cstr(argv[0]));
        return mispl_bool(1);
    }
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
    print_value(result);
    mispl_runtime_cleanup();
    return 0;
}
