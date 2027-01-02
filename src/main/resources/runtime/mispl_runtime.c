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

#ifndef _WIN32
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  ifndef _DEFAULT_SOURCE
#    define _DEFAULT_SOURCE
#  endif
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#include "mispl_sdk.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <direct.h>
#else
#include <dlfcn.h>
#include <regex.h>
#include <unistd.h>
#endif

#define MISPL_MAX_FILES 64
#define MISPL_MAX_TEXT_WIDTH 1000000

/* ============================================================================
 * MISPL dynamic value representation (passed as opaque ptr in LLVM 18 IR)
 * ============================================================================ */

typedef enum {
    MISPL_UNKNOWN  = 0,
    MISPL_INT      = 1,
    MISPL_FLOAT    = 2,
    MISPL_BOOL     = 3,
    MISPL_STRING   = 4,
    MISPL_OBJ      = 5,
    MISPL_ARRAY    = 6,
    MISPL_DICT     = 7,
    MISPL_NULL     = 8,
    MISPL_DECIMAL  = 9,
    MISPL_DATE     = 10,
    MISPL_DATETIME = 11,
    MISPL_BINARY   = 12,
    MISPL_FUNCTION = 13
} MisplKind;

typedef struct MisplValue MisplValue;

typedef struct {
    int64_t units;
    int32_t scale;
} MisplDecimal;

typedef struct {
    unsigned char* data;
    size_t len;
} MisplBytes;

typedef MisplValue* (*MisplClosureFn)(MisplValue* args, MisplValue* env);

typedef struct {
    MisplClosureFn fn;
    MisplValue* env;
} MisplClosure;

struct MisplValue {
    int32_t kind;
    union {
        int64_t i;
        double  f;
        char*   s;
        void*   p;
    } v;
};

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
    /* Open-addressing hash index: index+1 into keys/values, 0 = empty. */
    size_t* buckets;
    size_t bucket_cap;
} MisplDict;

/* Entry point emitted by the MISPL -> LLVM IR compiler */
extern MisplValue* mispl_main(void);

/* ============================================================================
 * Garbage-collected runtime heap (mark/sweep + conservative stack scan)
 *
 * Toutes les allocations persistantes du runtime passent par mispl_malloc().
 * Un collecteur mark-sweep récupère les blocs inaccessibles ; les racines
 * locales du code compilé sont retrouvées par balayage conservateur de la
 * pile et des registres, complété par les racines explicites du runtime
 * (contexte, erreur, frames). L'état est thread-local : chaque thread possède
 * son propre tas, ses fichiers ouverts et son état d'erreur.
 * ============================================================================ */

typedef struct GCBlock {
    size_t size;
    uint32_t magic;
    uint8_t marked;
    uint8_t trace; /* 1 = MisplValue (à tracer), 0 = bloc brut */
    struct GCBlock* next;
} GCBlock;

#define MISPL_GC_MAGIC 0x4d495350u
#define MISPL_GC_HDR (((sizeof(GCBlock) + 15u) / 16u) * 16u)

static _Thread_local GCBlock* g_gc_blocks = NULL;
static _Thread_local size_t g_gc_bytes = 0;
static _Thread_local size_t g_gc_threshold = 8u * 1024u * 1024u;
static _Thread_local size_t g_gc_collections = 0;
static _Thread_local GCBlock** g_gc_table = NULL;
static _Thread_local size_t g_gc_table_cap = 0;
static _Thread_local size_t g_gc_table_count = 0;
static _Thread_local void* g_gc_stack_bottom = NULL;
static _Thread_local int g_gc_in_collection = 0;

static void gc_trace_value(MisplValue* v);
static int val_to_int(MisplValue* v, int64_t* out);
size_t mispl_gc_collect(void);
MisplValue* mispl_call_value(MisplValue* callable, int32_t argc, MisplValue** argv);

static size_t gc_ptr_hash(const void* ptr) {
    uintptr_t x = (uintptr_t)ptr;
    x ^= x >> 33;
    x *= (uintptr_t)0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= (uintptr_t)0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return (size_t)x;
}

static void gc_table_insert_raw(GCBlock* b) {
    if (!g_gc_table || g_gc_table_cap == 0) return;
    void* key = (void*)((char*)b + MISPL_GC_HDR);
    size_t mask = g_gc_table_cap - 1;
    size_t slot = gc_ptr_hash(key) & mask;
    while (g_gc_table[slot]) slot = (slot + 1) & mask;
    g_gc_table[slot] = b;
}

static void gc_table_grow(size_t cap) {
    if (cap < 64) cap = 64;
    size_t p2 = 1;
    while (p2 < cap) p2 <<= 1;
    GCBlock** nt = (GCBlock**)calloc(p2, sizeof(GCBlock*));
    if (!nt) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    GCBlock** old = g_gc_table;
    size_t oldcap = g_gc_table_cap;
    g_gc_table = nt;
    g_gc_table_cap = p2;
    g_gc_table_count = 0;
    if (old) {
        for (size_t i = 0; i < oldcap; i++) {
            GCBlock* b = old[i];
            if (b) {
                g_gc_table_count++;
                gc_table_insert_raw(b);
            }
        }
        free(old);
    }
    for (GCBlock* b = g_gc_blocks; b; b = b->next) {
        void* key = (void*)((char*)b + MISPL_GC_HDR);
        if (!g_gc_table || g_gc_table_cap == 0) continue;
        /* Ne réinsérer que les blocs absents de l'ancienne table. */
        size_t mask = g_gc_table_cap - 1;
        size_t slot = gc_ptr_hash(key) & mask;
        int found = 0;
        while (g_gc_table[slot]) {
            if (g_gc_table[slot] == b) { found = 1; break; }
            slot = (slot + 1) & mask;
        }
        if (!found) {
            while (g_gc_table[slot]) slot = (slot + 1) & mask;
            g_gc_table[slot] = b;
            g_gc_table_count++;
        }
    }
}

static GCBlock* gc_find_block(const void* userptr) {
    if (!g_gc_table || g_gc_table_cap == 0 || !userptr) return NULL;
    size_t mask = g_gc_table_cap - 1;
    size_t slot = gc_ptr_hash(userptr) & mask;
    while (g_gc_table[slot]) {
        GCBlock* b = g_gc_table[slot];
        if ((void*)((char*)b + MISPL_GC_HDR) == userptr) return b;
        slot = (slot + 1) & mask;
    }
    return NULL;
}

static void* gc_alloc(size_t n, uint8_t trace) {
    if (n == 0) n = 1;
    if (!g_gc_in_collection && g_gc_bytes + n + MISPL_GC_HDR > g_gc_threshold) {
        (void)mispl_gc_collect();
    }
    GCBlock* b = (GCBlock*)malloc(MISPL_GC_HDR + n);
    if (!b) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    b->size = n;
    b->magic = MISPL_GC_MAGIC;
    b->marked = 0;
    b->trace = trace;
    b->next = g_gc_blocks;
    g_gc_blocks = b;
    g_gc_bytes += n + MISPL_GC_HDR;
    if (!g_gc_table || (g_gc_table_count + 1) * 2 >= g_gc_table_cap) {
        gc_table_grow(g_gc_table_cap ? g_gc_table_cap * 2 : 256);
    } else {
        void* key = (void*)((char*)b + MISPL_GC_HDR);
        size_t mask = g_gc_table_cap - 1;
        size_t slot = gc_ptr_hash(key) & mask;
        while (g_gc_table[slot]) slot = (slot + 1) & mask;
        g_gc_table[slot] = b;
        g_gc_table_count++;
    }
    void* user = (void*)((char*)b + MISPL_GC_HDR);
    memset(user, 0, n);
    return user;
}

static void* mispl_malloc(size_t n) {
    return gc_alloc(n, 0);
}

static MisplValue* alloc_value(void) {
    return (MisplValue*)gc_alloc(sizeof(MisplValue), 1);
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

static _Thread_local FILE* g_open_files[MISPL_MAX_FILES];

/* Racines runtime explicites, définies plus bas dans ce fichier. */
static void gc_mark_runtime_roots(void);
static void gc_mark_ptr(void* p);
static void mispl_clear_ctx(void);
static void mispl_runtime_reset_errors(void);

static void gc_mark_value_safe(MisplValue* v) {
    if (!v) return;
    if (v == NULL) return;
    /* Les constantes statiques ne sont pas dans le tas. */
    if (!gc_find_block(v)) return;
    gc_mark_ptr(v);
}

static void gc_scan_word(uintptr_t w) {
    if (w < 4096) return;
    void* p = (void*)w;
    if (gc_find_block(p)) gc_mark_ptr(p);
}

static void gc_scan_stack(void) {
    jmp_buf regs;
    memset(&regs, 0, sizeof(regs));
    if (setjmp(regs) == 0) {
        const unsigned char* rp = (const unsigned char*)&regs;
        for (size_t offset = 0; offset + sizeof(uintptr_t) <= sizeof(regs);
             offset += sizeof(uintptr_t)) {
            uintptr_t word = 0;
            memcpy(&word, rp + offset, sizeof(word));
            gc_scan_word(word);
        }
    }
    volatile char here = 0;
    uintptr_t cur = (uintptr_t)&here;
    if (!g_gc_stack_bottom) {
        g_gc_stack_bottom = (void*)&here;
        return;
    }
    uintptr_t bottom = (uintptr_t)g_gc_stack_bottom;
    uintptr_t lo = cur < bottom ? cur : bottom;
    uintptr_t hi = cur < bottom ? bottom : cur;
    lo &= ~(uintptr_t)(sizeof(uintptr_t) - 1);
    for (uintptr_t p = lo; p + sizeof(uintptr_t) <= hi; p += sizeof(uintptr_t)) {
        uintptr_t w = *(uintptr_t*)p;
        gc_scan_word(w);
    }
}

static void gc_mark_ptr(void* p) {
    if (!p) return;
    GCBlock* b = gc_find_block(p);
    if (!b || b->marked) return;
    b->marked = 1;
    if (b->trace) gc_trace_value((MisplValue*)p);
}

static void gc_mark_array_container(MisplArray* a) {
    if (!a) return;
    gc_mark_ptr(a);
    if (a->items) gc_mark_ptr(a->items);
    for (size_t i = 0; i < a->len; i++) {
        MisplValue* item = a->items[i];
        if (item) gc_mark_value_safe(item);
    }
}

static void gc_mark_dict_container(MisplDict* d) {
    if (!d) return;
    gc_mark_ptr(d);
    if (d->keys) gc_mark_ptr(d->keys);
    if (d->values) gc_mark_ptr(d->values);
    if (d->buckets) gc_mark_ptr(d->buckets);
    for (size_t i = 0; i < d->len; i++) {
        if (d->keys && d->keys[i]) gc_mark_ptr(d->keys[i]);
        if (d->values && d->values[i]) gc_mark_value_safe(d->values[i]);
    }
}

static void gc_trace_value(MisplValue* v) {
    if (!v) return;
    switch (v->kind) {
        case MISPL_STRING:
        case MISPL_OBJ:
            if (v->v.s) gc_mark_ptr(v->v.s);
            break;
        case MISPL_ARRAY:
            gc_mark_array_container((MisplArray*)v->v.p);
            break;
        case MISPL_DICT:
            gc_mark_dict_container((MisplDict*)v->v.p);
            break;
        case MISPL_DECIMAL:
        case MISPL_BINARY:
            if (v->v.p) {
                gc_mark_ptr(v->v.p);
                if (v->kind == MISPL_BINARY) {
                    MisplBytes* b = (MisplBytes*)v->v.p;
                    if (b->data) gc_mark_ptr(b->data);
                }
            }
            break;
        case MISPL_FUNCTION:
            if (v->v.p) {
                MisplClosure* c = (MisplClosure*)v->v.p;
                gc_mark_ptr(c);
                if (c->env) gc_mark_value_safe(c->env);
            }
            break;
        default:
            break;
    }
}

static void gc_rebuild_table(size_t count_hint) {
    size_t cap = 64;
    while (cap < count_hint * 4 + 16) cap <<= 1;
    GCBlock** nt = (GCBlock**)calloc(cap, sizeof(GCBlock*));
    if (!nt) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    free(g_gc_table);
    g_gc_table = nt;
    g_gc_table_cap = cap;
    g_gc_table_count = 0;
    for (GCBlock* b = g_gc_blocks; b; b = b->next) {
        gc_table_insert_raw(b);
        g_gc_table_count++;
    }
}

size_t mispl_gc_collect(void) {
    if (g_gc_in_collection) return 0;
    g_gc_in_collection = 1;
    size_t before = g_gc_bytes;

    gc_mark_runtime_roots();
    gc_scan_stack();

    GCBlock** pp = &g_gc_blocks;
    size_t remaining = 0;
    size_t bytes = 0;
    while (*pp) {
        GCBlock* b = *pp;
        if (!b->marked) {
            *pp = b->next;
            free(b);
        } else {
            b->marked = 0;
            pp = &b->next;
            remaining++;
            bytes += b->size + MISPL_GC_HDR;
        }
    }
    g_gc_bytes = bytes;
    g_gc_collections++;
    gc_rebuild_table(remaining);
    size_t threshold = bytes * 2;
    if (threshold < 1024u * 1024u) threshold = 1024u * 1024u;
    g_gc_threshold = threshold >= 1024u * 1024u ? threshold : 1024u * 1024u;
    g_gc_in_collection = 0;
    return before > bytes ? before - bytes : 0;
}

void mispl_gc_safe_point(void) {
    if (g_gc_bytes > g_gc_threshold) {
        (void)mispl_gc_collect();
    }
}

void mispl_runtime_thread_init(void* stack_marker) {
    if (stack_marker) g_gc_stack_bottom = stack_marker;
}

void mispl_runtime_cleanup(void) {
    for (int i = 0; i < MISPL_MAX_FILES; i++) {
        if (g_open_files[i]) {
            fclose(g_open_files[i]);
            g_open_files[i] = NULL;
        }
    }
    GCBlock* cur = g_gc_blocks;
    while (cur) {
        GCBlock* next = cur->next;
        free(cur);
        cur = next;
    }
    g_gc_blocks = NULL;
    g_gc_bytes = 0;
    free(g_gc_table);
    g_gc_table = NULL;
    g_gc_table_cap = 0;
    g_gc_table_count = 0;
    g_gc_in_collection = 0;
    g_gc_collections = 0;
    g_gc_threshold = 8u * 1024u * 1024u;
    g_gc_stack_bottom = NULL;
    /* Les racines runtime sont remises à zéro par les fonctions dédiées. */
    mispl_clear_ctx();
    mispl_runtime_reset_errors();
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

static _Thread_local char g_last_error[512] = "";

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
static MisplValue g_null    = { MISPL_NULL,    { .i = 0 } };

MisplValue* mispl_unknown(void) {
    return &g_unknown;
}

MisplValue* mispl_int(int64_t val) {
    MisplValue* r = alloc_value();
    r->kind = MISPL_INT;
    r->v.i = val;
    return r;
}

MisplValue* mispl_float(double val) {
    MisplValue* r = alloc_value();
    r->kind = MISPL_FLOAT;
    r->v.f = val;
    return r;
}

MisplValue* mispl_bool(int32_t val) {
    return val ? &g_true : &g_false;
}

MisplValue* mispl_str(const char* s) {
    MisplValue* r = alloc_value();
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
    MisplValue* r = alloc_value();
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

static _Thread_local CtxEntry* g_ctx = NULL;

static void mispl_clear_ctx(void) {
    g_ctx = NULL;
}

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
 * Extended backend value types: NULL, DECIMAL, DATE/DATETIME, BINARY, FUNCTION
 * ============================================================================ */

MisplValue* mispl_null(void) {
    return &g_null;
}

static int64_t pow10_i64(int32_t n) {
    int64_t r = 1;
    for (int32_t i = 0; i < n && i < 18; i++) r *= 10;
    return r;
}

static __int128 pow10_i128(int32_t n) {
    __int128 r = 1;
    for (int32_t i = 0; i < n && i < 38; i++) r *= 10;
    return r;
}

static MisplValue* dec_make(int64_t units, int32_t scale) {
    if (scale < 0) scale = 0;
    if (scale > 18) scale = 18;
    MisplDecimal* d = (MisplDecimal*)mispl_malloc(sizeof(MisplDecimal));
    d->units = units;
    d->scale = scale;
    MisplValue* v = alloc_value();
    v->kind = MISPL_DECIMAL;
    v->v.p = d;
    return v;
}

static int dec_parse_str(const char* text, int64_t* units_out, int32_t* scale_out) {
    if (!text) return 0;
    while (*text && isspace((unsigned char)*text)) text++;
    if (!*text) return 0;
    int neg = 0;
    if (*text == '+' || *text == '-') {
        if (*text == '-') neg = 1;
        text++;
    }
    __int128 units = 0;
    int digits = 0;
    int32_t scale = 0;
    int seen_dot = 0;
    int seen_exp = 0;
    int exp_val = 0;
    int exp_neg = 0;
    while (*text) {
        char c = *text;
        if (c >= '0' && c <= '9') {
            units = units * 10 + (c - '0');
            if (seen_dot) scale++;
            if (++digits > 30) return 0;
            text++;
        } else if (c == '.' && !seen_dot && !seen_exp) {
            seen_dot = 1;
            text++;
        } else if ((c == 'e' || c == 'E') && !seen_exp) {
            seen_exp = 1;
            text++;
            if (*text == '+' || *text == '-') {
                exp_neg = (*text == '-');
                text++;
            }
            if (!isdigit((unsigned char)*text)) return 0;
            while (isdigit((unsigned char)*text)) {
                if (exp_val < 1000) exp_val = exp_val * 10 + (*text - '0');
                text++;
            }
        } else if (isspace((unsigned char)c)) {
            text++;
        } else {
            return 0;
        }
    }
    if (digits == 0) return 0;
    int32_t final_scale = scale;
    if (seen_exp) {
        int e = exp_neg ? -exp_val : exp_val;
        final_scale = scale - e;
        if (final_scale < 0) {
            units *= pow10_i128(-final_scale);
            final_scale = 0;
        }
    }
    while (final_scale > 18) {
        __int128 d = pow10_i128(final_scale - 18);
        __int128 q = units / d;
        units = q;
        final_scale = 18;
    }
    if (neg) units = -units;
    if (units > (__int128)INT64_MAX || units < (__int128)INT64_MIN) return 0;
    *units_out = (int64_t)units;
    *scale_out = final_scale;
    return 1;
}

static int64_t dec_rescale_units(int64_t units, int32_t from, int32_t to) {
    if (to == from) return units;
    if (to > from) {
        __int128 r = (__int128)units * pow10_i128(to - from);
        if (r > (__int128)INT64_MAX || r < (__int128)INT64_MIN) return units;
        return (int64_t)r;
    }
    int64_t div = pow10_i64(from - to);
    if (div <= 0) return units;
    int64_t q = units / div;
    int64_t rem = units % div;
    int64_t absrem = rem < 0 ? -rem : rem;
    if (absrem * 2 >= div) q += units < 0 ? -1 : 1;
    return q;
}

static int dec_from_value(MisplValue* v, int64_t* units, int32_t* scale) {
    if (!v) return 0;
    if (v->kind == MISPL_DECIMAL) {
        MisplDecimal* d = (MisplDecimal*)v->v.p;
        if (!d) return 0;
        *units = d->units;
        *scale = d->scale;
        return 1;
    }
    if (v->kind == MISPL_INT) {
        *units = v->v.i;
        *scale = 0;
        return 1;
    }
    if (v->kind == MISPL_FLOAT) {
        char buf[128];
        snprintf(buf, sizeof(buf), "%.15g", v->v.f);
        return dec_parse_str(buf, units, scale);
    }
    if (v->kind == MISPL_STRING && v->v.s) {
        return dec_parse_str(v->v.s, units, scale);
    }
    return 0;
}

static char* dec_format_alloc(int64_t units, int32_t scale) {
    if (scale < 0) scale = 0;
    char buf[96];
    int neg = units < 0;
    uint64_t mag = neg ? (uint64_t)(-(units + 1)) + 1u : (uint64_t)units;
    if (scale == 0) {
        snprintf(buf, sizeof(buf), "%s%llu", neg ? "-" : "", (unsigned long long)mag);
        return mispl_strdup(buf);
    }
    uint64_t div = (uint64_t)pow10_i64(scale);
    uint64_t ip = mag / div;
    uint64_t fp = mag % div;
    if ((int64_t)mag < 0) { /* defensive */ }
    snprintf(buf, sizeof(buf), "%s%llu.%0*llu", neg ? "-" : "",
             (unsigned long long)ip, (int)scale, (unsigned long long)fp);
    return mispl_strdup(buf);
}

/* ---- Dates / heures (epoch UTC, algorithmes civil <-> jours) ------------ */

static int64_t days_from_civil(int y, unsigned m, unsigned d) {
    int64_t yr = y;
    yr -= m <= 2;
    int64_t era = (yr >= 0 ? yr : yr - 399) / 400;
    unsigned yoe = (unsigned)(yr - era * 400);
    unsigned doy = (153u * (m + (m > 2 ? -3 : 9)) + 2u) / 5u + d - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int* y, unsigned* m, unsigned* d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int64_t yr = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    unsigned mp = (5u * doy + 2u) / 153u;
    unsigned dd = doy - (153u * mp + 2u) / 5u + 1u;
    unsigned mm = mp + (mp < 10 ? 3 : -9);
    yr += (mm <= 2);
    *y = (int)yr;
    *m = mm;
    *d = dd;
}

static int parse_date_text(const char* text, int64_t* epoch_out, int* has_time) {
    if (!text) return 0;
    while (*text && isspace((unsigned char)*text)) text++;
    int y = 0, mo = 0, d = 0, hh = 0, mi = 0, ss = 0;
    int consumed = 0;
    if (sscanf(text, "%d-%d-%d%n", &y, &mo, &d, &consumed) < 3) return 0;
    if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
    const char* p = text + consumed;
    int ht = 0;
    if (*p == 'T' || *p == 't' || *p == ' ') {
        p++;
        if (sscanf(p, "%d:%d:%d", &hh, &mi, &ss) >= 2) {
            ht = 1;
            if (hh < 0 || hh > 23 || mi < 0 || mi > 59 || ss < 0 || ss > 60) return 0;
        }
    } else if (strchr(text, ':')) {
        return 0;
    }
    *epoch_out = days_from_civil(y, (unsigned)mo, (unsigned)d) * 86400LL
                 + hh * 3600LL + mi * 60LL + ss;
    if (has_time) *has_time = ht;
    return 1;
}

static char* date_format_iso(int64_t epoch, int with_time) {
    int64_t days = epoch / 86400;
    int64_t secs = epoch % 86400;
    if (secs < 0) { secs += 86400; days--; }
    int y; unsigned m, d;
    civil_from_days(days, &y, &m, &d);
    char buf[64];
    if (!with_time) {
        snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
    } else {
        int hh = (int)(secs / 3600);
        int mi = (int)((secs % 3600) / 60);
        int ss = (int)(secs % 60);
        snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02d:%02d:%02dZ", y, m, d, hh, mi, ss);
    }
    return mispl_strdup(buf);
}

static MisplValue* make_date_value(int64_t epoch, int with_time) {
    MisplValue* v = alloc_value();
    v->kind = with_time ? MISPL_DATETIME : MISPL_DATE;
    v->v.i = epoch;
    return v;
}

/* ---- Binary values ------------------------------------------------------- */

static MisplValue* make_bytes(const void* data, size_t len) {
    MisplBytes* b = (MisplBytes*)mispl_malloc(sizeof(MisplBytes));
    b->data = (unsigned char*)mispl_malloc(len + 1);
    if (len > 0 && data) memcpy(b->data, data, len);
    b->data[len] = 0;
    b->len = len;
    MisplValue* v = alloc_value();
    v->kind = MISPL_BINARY;
    v->v.p = b;
    return v;
}

static char* bytes_text_alloc(const unsigned char* data, size_t len) {
    char* out = (char*)mispl_malloc(len + 1);
    if (len > 0 && data) memcpy(out, data, len);
    out[len] = '\0';
    return out;
}

static const char b64_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char* base64_encode_alloc(const unsigned char* data, size_t len) {
    size_t out_len = ((len + 2) / 3) * 4;
    char* out = (char*)mispl_malloc(out_len + 1);
    size_t j = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t b0 = i < len ? data[i] : 0;
        uint32_t b1 = i + 1 < len ? data[i + 1] : 0;
        uint32_t b2 = i + 2 < len ? data[i + 2] : 0;
        uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out[j++] = b64_table[(triple >> 18) & 0x3f];
        out[j++] = b64_table[(triple >> 12) & 0x3f];
        out[j++] = i + 1 < len ? b64_table[(triple >> 6) & 0x3f] : '=';
        out[j++] = i + 2 < len ? b64_table[triple & 0x3f] : '=';
    }
    out[j] = '\0';
    return out;
}

static int b64_value(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static unsigned char* base64_decode_alloc(const char* text, size_t* len_out) {
    if (!text) { *len_out = 0; return (unsigned char*)mispl_malloc(1); }
    size_t n = strlen(text);
    unsigned char* out = (unsigned char*)mispl_malloc((n / 4 + 2) * 3 + 1);
    size_t j = 0;
    uint32_t buf = 0;
    int bits = 0;
    for (size_t i = 0; i < n; i++) {
        int c = (unsigned char)text[i];
        if (isspace(c)) continue;
        if (c == '=') break;
        int v = b64_value(c);
        if (v < 0) { *len_out = 0; return out; }
        buf = (buf << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[j++] = (unsigned char)((buf >> bits) & 0xff);
        }
    }
    *len_out = j;
    return out;
}

static char* hex_encode_alloc(const unsigned char* data, size_t len) {
    static const char hex[] = "0123456789abcdef";
    char* out = (char*)mispl_malloc(len * 2 + 1);
    for (size_t i = 0; i < len; i++) {
        out[i * 2] = hex[(data[i] >> 4) & 0xf];
        out[i * 2 + 1] = hex[data[i] & 0xf];
    }
    out[len * 2] = '\0';
    return out;
}

static int hex_nibble(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* ============================================================================
 * Conversion helpers
 * ============================================================================ */

static void append_value_repr(MisplBuf* b, MisplValue* v, int depth);

static const char* val_to_cstr(MisplValue* v) {
    if (!v || v->kind == MISPL_UNKNOWN) return "";
    if (v->kind == MISPL_NULL) return "NULL";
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
    if (v->kind == MISPL_DECIMAL) {
        MisplDecimal* d = (MisplDecimal*)v->v.p;
        if (!d) return "";
        return dec_format_alloc(d->units, d->scale);
    }
    if (v->kind == MISPL_DATE) return date_format_iso(v->v.i, 0);
    if (v->kind == MISPL_DATETIME) return date_format_iso(v->v.i, 1);
    if (v->kind == MISPL_BINARY) {
        MisplBytes* b = (MisplBytes*)v->v.p;
        if (!b) return "";
        return bytes_text_alloc(b->data, b->len);
    }
    if (v->kind == MISPL_FUNCTION) return "<FUNCTION>";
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
        case MISPL_NULL:
            mbuf_append(b, "null");
            break;
        case MISPL_DECIMAL:
            mbuf_append(b, val_to_cstr(v));
            break;
        case MISPL_DATE:
        case MISPL_DATETIME:
            append_quoted(b, val_to_cstr(v));
            break;
        case MISPL_BINARY: {
            MisplBytes* bb = (MisplBytes*)v->v.p;
            char* b64 = base64_encode_alloc(bb ? bb->data : NULL, bb ? bb->len : 0);
            mbuf_append(b, "bytes:");
            mbuf_append(b, b64);
            break;
        }
        case MISPL_FUNCTION:
            mbuf_append(b, "<FUNCTION>");
            break;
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

static size_t dict_hash_key(const char* key) {
    /* FNV-1a 64 bits, sensible à la casse comme l'ancien comportement. */
    uint64_t h = 1469598103934665603ULL;
    const unsigned char* p = (const unsigned char*)(key ? key : "");
    while (*p) {
        h ^= (uint64_t)*p++;
        h *= 1099511628211ULL;
    }
    return (size_t)h;
}

static void dict_rebuild_buckets(MisplDict* d, size_t min_cap) {
    if (!d) return;
    size_t cap = 16;
    while (cap < min_cap) cap <<= 1;
    if (d->bucket_cap == cap && d->buckets) {
        memset(d->buckets, 0, cap * sizeof(size_t));
    } else {
        d->buckets = (size_t*)mispl_malloc(cap * sizeof(size_t));
        d->bucket_cap = cap;
    }
    size_t mask = cap - 1;
    for (size_t i = 0; i < d->len; i++) {
        size_t slot = dict_hash_key(d->keys[i]) & mask;
        while (d->buckets[slot] != 0) slot = (slot + 1) & mask;
        d->buckets[slot] = i + 1;
    }
}

static void dict_bucket_insert(MisplDict* d, size_t idx) {
    if (!d) return;
    if (!d->buckets || (d->len + 1) * 10 >= d->bucket_cap * 7) {
        dict_rebuild_buckets(d, (d->len + 2) * 2);
        return;
    }
    size_t mask = d->bucket_cap - 1;
    size_t slot = dict_hash_key(d->keys[idx]) & mask;
    while (d->buckets[slot] != 0) slot = (slot + 1) & mask;
    d->buckets[slot] = idx + 1;
}

static int dict_find(const MisplDict* d, const char* key) {
    if (!d || !key) return -1;
    if (!d->buckets || d->bucket_cap == 0) {
        for (size_t i = 0; i < d->len; i++) {
            if (strcmp(d->keys[i], key) == 0) return (int)i;
        }
        return -1;
    }
    size_t mask = d->bucket_cap - 1;
    size_t slot = dict_hash_key(key) & mask;
    for (;;) {
        size_t v = d->buckets[slot];
        if (v == 0) return -1;
        size_t idx = v - 1;
        if (idx < d->len && strcmp(d->keys[idx], key) == 0) return (int)idx;
        slot = (slot + 1) & mask;
    }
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
    size_t new_idx = d->len;
    d->keys[new_idx] = mispl_strdup(key);
    d->values[new_idx] = value ? value : mispl_unknown();
    d->len++;
    dict_bucket_insert(d, new_idx);
}

static MisplValue* make_empty_array(void) {
    MisplArray* a = (MisplArray*)mispl_malloc(sizeof(MisplArray));
    a->items = NULL;
    a->len = 0;
    a->cap = 0;
    MisplValue* v = alloc_value();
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
    d->buckets = NULL;
    d->bucket_cap = 0;
    MisplValue* v = alloc_value();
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

#define MISPL_MAX_FRAMES 128
#define MISPL_MAX_STACK 64

typedef struct {
    int active;
    char message[512];
    char code[64];
    char type[64];
    MisplValue* value;
    int line;
    char function[128];
    char stack[MISPL_MAX_STACK][160];
    int stack_len;
} MisplErrorState;

typedef struct {
    const char* name;
    int line;
} MisplFrame;

static _Thread_local MisplErrorState g_error_state;
static _Thread_local MisplValue* g_last_error_captured = NULL;
static _Thread_local MisplFrame g_frames[MISPL_MAX_FRAMES];
static _Thread_local int g_frame_count = 0;
static _Thread_local int g_current_line = 0;

void mispl_frame_push(const char* name) {
    if (g_frame_count < MISPL_MAX_FRAMES) {
        g_frames[g_frame_count].name = name ? name : "?";
        g_frames[g_frame_count].line = 0;
        g_frame_count++;
    }
}

void mispl_frame_pop(void) {
    if (g_frame_count > 0) g_frame_count--;
}

void mispl_set_line(int32_t line) {
    g_current_line = line;
    if (g_frame_count > 0) g_frames[g_frame_count - 1].line = line;
}

static void error_snapshot_location(void) {
    g_error_state.line = g_current_line;
    g_error_state.stack_len = 0;
    g_error_state.function[0] = '\0';
    for (int i = 0; i < g_frame_count && g_error_state.stack_len < MISPL_MAX_STACK; i++) {
        const char* name = g_frames[i].name ? g_frames[i].name : "?";
        if (i == g_frame_count - 1) {
            snprintf(g_error_state.function, sizeof(g_error_state.function), "%s", name);
        }
        snprintf(g_error_state.stack[g_error_state.stack_len],
                 sizeof(g_error_state.stack[g_error_state.stack_len]),
                 "%s:%d", name, g_frames[i].line);
        g_error_state.stack_len++;
    }
    if (g_error_state.function[0] == '\0' && g_error_state.stack_len > 0) {
        snprintf(g_error_state.function, sizeof(g_error_state.function), "%s",
                 g_frames[g_frame_count - 1].name ? g_frames[g_frame_count - 1].name : "?");
    }
}

static void error_set_fields(const char* message, const char* code, const char* type, MisplValue* value) {
    g_error_state.active = 1;
    snprintf(g_error_state.message, sizeof(g_error_state.message), "%s", message ? message : "");
    snprintf(g_error_state.code, sizeof(g_error_state.code), "%s", code ? code : "ERROR");
    snprintf(g_error_state.type, sizeof(g_error_state.type), "%s", type ? type : "Error");
    g_error_state.value = value ? value : mispl_unknown();
    error_snapshot_location();
}

static void mispl_runtime_reset_errors(void) {
    memset(&g_error_state, 0, sizeof(g_error_state));
    g_last_error_captured = NULL;
    g_frame_count = 0;
    g_current_line = 0;
}

static void gc_mark_runtime_roots(void) {
    if (g_error_state.value) gc_mark_value_safe(g_error_state.value);
    if (g_last_error_captured) gc_mark_value_safe(g_last_error_captured);
    for (CtxEntry* e = g_ctx; e; e = e->next) {
        gc_mark_ptr(e);
        if (e->key) gc_mark_ptr(e->key);
        if (e->val) gc_mark_value_safe(e->val);
    }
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
        int li = dict_find(d, "Line");
        if (li >= 0) {
            int64_t lv = 0;
            if (val_to_int(d->values[li], &lv)) g_error_state.line = (int)lv;
        }
        int fi = dict_find(d, "Function");
        if (fi >= 0 && d->values[fi]) {
            snprintf(g_error_state.function, sizeof(g_error_state.function), "%s",
                     val_to_cstr(d->values[fi]));
        }
        int si = dict_find(d, "Stack");
        if (si >= 0 && d->values[si] && d->values[si]->kind == MISPL_ARRAY) {
            MisplArray* arr = as_array(d->values[si]);
            g_error_state.stack_len = 0;
            for (size_t k = 0; arr && k < arr->len && g_error_state.stack_len < MISPL_MAX_STACK; k++) {
                snprintf(g_error_state.stack[g_error_state.stack_len],
                         sizeof(g_error_state.stack[g_error_state.stack_len]),
                         "%s", val_to_cstr(arr->items[k]));
                g_error_state.stack_len++;
            }
        }
        return mispl_unknown();
    }
    if (value->kind == MISPL_STRING) {
        error_set_fields(val_to_cstr(value), "THROW", "Error", value);
        return mispl_unknown();
    }
    error_set_fields(val_to_cstr(value), "THROW", "Error", value);
    return mispl_unknown();
}

static MisplValue* error_stack_array(void) {
    MisplValue* arr = make_empty_array();
    MisplArray* a = as_array(arr);
    for (int i = 0; i < g_error_state.stack_len; i++) {
        array_push_raw(a, mispl_str(g_error_state.stack[i]));
    }
    return arr;
}

static void error_dict_fill(MisplValue* info) {
    MisplDict* d = as_dict(info);
    dict_set_raw(d, "Message", mispl_str(g_error_state.message));
    dict_set_raw(d, "Code", mispl_str(g_error_state.code));
    dict_set_raw(d, "Type", mispl_str(g_error_state.type));
    dict_set_raw(d, "Value", g_error_state.value ? g_error_state.value : mispl_unknown());
    dict_set_raw(d, "Line", mispl_int(g_error_state.line));
    dict_set_raw(d, "Function", mispl_str(g_error_state.function));
    dict_set_raw(d, "Stack", error_stack_array());
}

MisplValue* mispl_capture_error(void) {
    MisplValue* info = make_empty_dict();
    error_dict_fill(info);
    g_last_error_captured = info;
    g_error_state.active = 0;
    return info;
}

MisplValue* mispl_fatal_error(void) {
    fprintf(stderr, "Erreur MISPL non geree [%s] : %s\n",
            g_error_state.code[0] ? g_error_state.code : "ERROR",
            g_error_state.message[0] ? g_error_state.message : "Erreur");
    if (g_error_state.function[0] || g_error_state.line > 0) {
        fprintf(stderr, "  a %s (ligne %d)\n",
                g_error_state.function[0] ? g_error_state.function : "?",
                g_error_state.line);
    }
    for (int i = g_error_state.stack_len - 1; i >= 0; i--) {
        fprintf(stderr, "  pile : %s\n", g_error_state.stack[i]);
    }
    fflush(stderr);
    exit(1);
    return mispl_unknown();
}

static int val_to_double(MisplValue* v, double* out) {
    if (!v) return 0;
    if (v->kind == MISPL_INT) { *out = (double)v->v.i; return 1; }
    if (v->kind == MISPL_FLOAT) { *out = v->v.f; return 1; }
    if (v->kind == MISPL_BOOL) { *out = v->v.i ? 1.0 : 0.0; return 1; }
    if (v->kind == MISPL_DECIMAL) {
        MisplDecimal* d = (MisplDecimal*)v->v.p;
        if (!d) return 0;
        *out = (double)d->units / (double)pow10_i64(d->scale);
        return 1;
    }
    if ((v->kind == MISPL_DATE || v->kind == MISPL_DATETIME)) {
        *out = (double)v->v.i;
        return 1;
    }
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
    if (v->kind == MISPL_DECIMAL) {
        MisplDecimal* d = (MisplDecimal*)v->v.p;
        if (!d) return 0;
        int64_t div = pow10_i64(d->scale);
        *out = div ? d->units / div : d->units;
        return 1;
    }
    if (v->kind == MISPL_DATE || v->kind == MISPL_DATETIME) { *out = v->v.i; return 1; }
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
        case MISPL_NULL:    return 0;
        case MISPL_BOOL:    return v->v.i != 0 ? 1 : 0;
        case MISPL_INT:     return v->v.i != 0 ? 1 : 0;
        case MISPL_FLOAT:   return v->v.f != 0.0 ? 1 : 0;
        case MISPL_STRING:  return (v->v.s && v->v.s[0] != '\0') ? 1 : 0;
        case MISPL_OBJ:     return 1;
        case MISPL_ARRAY:   return as_array(v) && as_array(v)->len > 0 ? 1 : 0;
        case MISPL_DICT:    return as_dict(v) && as_dict(v)->len > 0 ? 1 : 0;
        case MISPL_DECIMAL: {
            MisplDecimal* d = (MisplDecimal*)v->v.p;
            return d && d->units != 0 ? 1 : 0;
        }
        case MISPL_DATE:
        case MISPL_DATETIME: return v->v.i != 0 ? 1 : 0;
        case MISPL_BINARY: {
            MisplBytes* b = (MisplBytes*)v->v.p;
            return b && b->len > 0 ? 1 : 0;
        }
        case MISPL_FUNCTION: return 1;
        default:            return 0;
    }
}

/* ============================================================================
 * Arithmetic, string concatenation, unary & logical operators
 * ============================================================================ */

static int is_decimal_operand(MisplValue* v) {
    return v && (v->kind == MISPL_DECIMAL || v->kind == MISPL_INT);
}

static MisplValue* dec_binary(MisplValue* a, MisplValue* b, int op) {
    int64_t au = 0, bu = 0;
    int32_t as = 0, bs = 0;
    if (!dec_from_value(a, &au, &as) || !dec_from_value(b, &bu, &bs)) return mispl_unknown();
    if (op == 0 || op == 1) {
        int32_t sc = as > bs ? as : bs;
        int64_t ax = dec_rescale_units(au, as, sc);
        int64_t bx = dec_rescale_units(bu, bs, sc);
        __int128 r = (__int128)ax + (op == 0 ? (__int128)bx : -(__int128)bx);
        if (r > (__int128)INT64_MAX || r < (__int128)INT64_MIN) return mispl_unknown();
        if (op == 1 && a->kind != MISPL_DECIMAL && b->kind != MISPL_DECIMAL) return mispl_int((int64_t)r);
        return dec_make((int64_t)r, sc);
    }
    if (op == 2) {
        int32_t sc = as + bs;
        __int128 r = (__int128)au * (__int128)bu;
        if (r > (__int128)INT64_MAX || r < (__int128)INT64_MIN) return mispl_unknown();
        if (sc <= 18) return dec_make((int64_t)r, sc);
        return dec_make((int64_t)(r / pow10_i128(sc - 18)), 18);
    }
    if (bu == 0) return mispl_unknown();
    int32_t sc = as > bs ? as : bs;
    __int128 q = 0;
    __int128 rem = 0;
    for (; sc <= 12; sc++) {
        __int128 num = (__int128)au * pow10_i128(sc + bs);
        __int128 den = (__int128)bu * pow10_i128(as);
        q = num / den;
        rem = num % den;
        if (rem == 0) break;
    }
    if (sc > 12) {
        sc = 12;
        __int128 num = (__int128)au * pow10_i128(sc + bs);
        __int128 den = (__int128)bu * pow10_i128(as);
        q = num / den;
        rem = num % den;
        if (rem < 0) rem = -rem;
        __int128 den_abs = den < 0 ? -den : den;
        if (rem * 2 >= den_abs) q += ((num < 0) != (den < 0)) ? -1 : 1;
    }
    if (q > (__int128)INT64_MAX || q < (__int128)INT64_MIN) return mispl_unknown();
    return dec_make((int64_t)q, sc);
}

MisplValue* mispl_add(MisplValue* a, MisplValue* b) {
    if (!a) a = &g_unknown;
    if (!b) b = &g_unknown;

    if (a->kind == MISPL_DECIMAL || b->kind == MISPL_DECIMAL) {
        if ((a->kind == MISPL_DECIMAL || a->kind == MISPL_INT) &&
            (b->kind == MISPL_DECIMAL || b->kind == MISPL_INT)) {
            return dec_binary(a, b, 0);
        }
    }
    if (a->kind == MISPL_STRING || b->kind == MISPL_STRING) {
        const char* sa = val_to_cstr(a);
        const char* sb = val_to_cstr(b);
        size_t la = strlen(sa);
        size_t lb = strlen(sb);
        char* buf = (char*)mispl_malloc(la + lb + 1);
        memcpy(buf, sa, la);
        memcpy(buf + la, sb, lb);
        buf[la + lb] = '\0';
        MisplValue* r = alloc_value();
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
    if (a->kind == MISPL_DECIMAL || b->kind == MISPL_DECIMAL) {
        if (is_decimal_operand(a) && is_decimal_operand(b)) return dec_binary(a, b, 1);
    }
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
    if (a->kind == MISPL_DECIMAL || b->kind == MISPL_DECIMAL) {
        if (is_decimal_operand(a) && is_decimal_operand(b)) return dec_binary(a, b, 2);
    }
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
    if (a->kind == MISPL_DECIMAL || b->kind == MISPL_DECIMAL) {
        if (is_decimal_operand(a) && is_decimal_operand(b)) return dec_binary(a, b, 3);
    }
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
    if (a->kind == MISPL_DECIMAL) {
        MisplDecimal* d = (MisplDecimal*)a->v.p;
        if (!d) return mispl_unknown();
        if (d->units == INT64_MIN) return mispl_unknown();
        return dec_make(-d->units, d->scale);
    }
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
    if (a->kind == MISPL_NULL && b->kind == MISPL_NULL) return 0;
    if ((a->kind == MISPL_UNKNOWN && b->kind == MISPL_NULL) ||
        (a->kind == MISPL_NULL && b->kind == MISPL_UNKNOWN)) {
        return 0;
    }
    if (a->kind == MISPL_UNKNOWN || b->kind == MISPL_UNKNOWN) {
        *comparable = 0;
        return 0;
    }
    if (a->kind == MISPL_NULL || b->kind == MISPL_NULL) {
        *comparable = 0;
        return 0;
    }
    if ((a->kind == MISPL_DECIMAL || b->kind == MISPL_DECIMAL) &&
        (a->kind == MISPL_DECIMAL || a->kind == MISPL_INT) &&
        (b->kind == MISPL_DECIMAL || b->kind == MISPL_INT)) {
        int64_t au = 0, bu = 0;
        int32_t as = 0, bs = 0;
        if (dec_from_value(a, &au, &as) && dec_from_value(b, &bu, &bs)) {
            int32_t sc = as > bs ? as : bs;
            __int128 ax = (__int128)au * pow10_i128(sc - as);
            __int128 bx = (__int128)bu * pow10_i128(sc - bs);
            return (ax > bx) - (ax < bx);
        }
    }
    if ((a->kind == MISPL_DATE || a->kind == MISPL_DATETIME) &&
        (b->kind == MISPL_DATE || b->kind == MISPL_DATETIME)) {
        return (a->v.i > b->v.i) - (a->v.i < b->v.i);
    }
    if (a->kind == MISPL_BINARY && b->kind == MISPL_BINARY) {
        MisplBytes* ba = (MisplBytes*)a->v.p;
        MisplBytes* bb = (MisplBytes*)b->v.p;
        size_t la = ba ? ba->len : 0, lb = bb ? bb->len : 0;
        size_t m = la < lb ? la : lb;
        int c = m ? memcmp(ba ? ba->data : NULL, bb ? bb->data : NULL, m) : 0;
        if (c != 0) return c < 0 ? -1 : 1;
        return (la > lb) - (la < lb);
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
    if (obj && obj->kind == MISPL_DICT) {
        MisplDict* d = as_dict(obj);
        int idx = dict_find(d, name ? name : "");
        if (idx >= 0 && d->values[idx] && d->values[idx]->kind == MISPL_FUNCTION) {
            return mispl_call_value(d->values[idx], argc, argv);
        }
    }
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
        case MISPL_NULL:   return mispl_str("NULL");
        case MISPL_DECIMAL:return mispl_str("DECIMAL");
        case MISPL_DATE:   return mispl_str("DATE");
        case MISPL_DATETIME: return mispl_str("DATETIME");
        case MISPL_BINARY: return mispl_str("BINARY");
        case MISPL_FUNCTION: return mispl_str("FUNCTION");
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
    dict_rebuild_buckets(d, d->len * 2 + 8);
    return mispl_bool(1);
}

static MisplValue* fn_dict_clear(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind != MISPL_DICT) return mispl_bool(0);
    MisplDict* d = as_dict(argv[0]);
    d->len = 0;
    dict_rebuild_buckets(d, 16);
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
        error_dict_fill(info);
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
 * Extended backend types, JSON, closures, iterators and memory diagnostics
 * ============================================================================ */

/* ---- Callable values / closures ----------------------------------------- */

MisplValue* mispl_make_function(void* fn, MisplValue* env) {
    MisplClosure* c = (MisplClosure*)mispl_malloc(sizeof(MisplClosure));
    c->fn = (MisplClosureFn)fn;
    c->env = env ? env : make_empty_dict();
    MisplValue* v = alloc_value();
    v->kind = MISPL_FUNCTION;
    v->v.p = c;
    return v;
}

MisplValue* mispl_call_value(MisplValue* callable, int32_t argc, MisplValue** argv) {
    if (!callable || callable->kind != MISPL_FUNCTION) return mispl_unknown();
    MisplClosure* c = (MisplClosure*)callable->v.p;
    if (!c || !c->fn) return mispl_unknown();
    MisplValue* args = mispl_make_array(argc, argv);
    return c->fn(args, c->env);
}

MisplValue* mispl_closure_arg(MisplValue* args, int32_t index) {
    if (!args || args->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(args);
    if (!a || index < 0 || (size_t)index >= a->len) return mispl_unknown();
    return a->items[index];
}

/* Mutable single-slot box used for variables captured by closures. */
MisplValue* mispl_box_new(MisplValue* initial) {
    MisplValue* box = make_empty_array();
    MisplArray* a = as_array(box);
    array_push_raw(a, initial ? initial : mispl_unknown());
    return box;
}

MisplValue* mispl_box_get(MisplValue* box) {
    if (!box || box->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(box);
    if (!a || a->len < 1) return mispl_unknown();
    return a->items[0];
}

MisplValue* mispl_box_set(MisplValue* box, MisplValue* value) {
    if (!box || box->kind != MISPL_ARRAY) return mispl_unknown();
    MisplArray* a = as_array(box);
    if (!a || a->len < 1) return mispl_unknown();
    a->items[0] = value ? value : mispl_unknown();
    return a->items[0];
}

/* ---- Iterators for FOREACH ---------------------------------------------- */

int64_t mispl_iter_count(MisplValue* container) {
    if (!container) return 0;
    if (container->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(container);
        return a ? (int64_t)a->len : 0;
    }
    if (container->kind == MISPL_DICT) {
        MisplDict* d = as_dict(container);
        return d ? (int64_t)d->len : 0;
    }
    if (container->kind == MISPL_STRING) {
        return (int64_t)strlen(val_to_cstr(container));
    }
    if (container->kind == MISPL_BINARY) {
        MisplBytes* b = (MisplBytes*)container->v.p;
        return b ? (int64_t)b->len : 0;
    }
    return 0;
}

MisplValue* mispl_iter_value(MisplValue* container, int64_t index) {
    if (!container || index < 0) return mispl_unknown();
    if (container->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(container);
        if (!a || (size_t)index >= a->len) return mispl_unknown();
        return a->items[index];
    }
    if (container->kind == MISPL_DICT) {
        MisplDict* d = as_dict(container);
        if (!d || (size_t)index >= d->len) return mispl_unknown();
        return d->values[index];
    }
    if (container->kind == MISPL_STRING) {
        const char* str = val_to_cstr(container);
        size_t len = strlen(str);
        if ((size_t)index >= len) return mispl_unknown();
        char buf[2] = { str[index], '\0' };
        return mispl_str(buf);
    }
    if (container->kind == MISPL_BINARY) {
        MisplBytes* b = (MisplBytes*)container->v.p;
        if (!b || (size_t)index >= b->len) return mispl_unknown();
        return mispl_int((int64_t)b->data[index]);
    }
    return mispl_unknown();
}

MisplValue* mispl_iter_key(MisplValue* container, int64_t index) {
    if (!container || index < 0) return mispl_unknown();
    if (container->kind == MISPL_ARRAY || container->kind == MISPL_STRING || container->kind == MISPL_BINARY) {
        return mispl_int(index);
    }
    if (container->kind == MISPL_DICT) {
        MisplDict* d = as_dict(container);
        if (!d || (size_t)index >= d->len) return mispl_unknown();
        return mispl_str(d->keys[index]);
    }
    return mispl_unknown();
}

/* ============================================================================
 * API native publique (mispl_sdk.h) + registre dynamique
 * ============================================================================ */

int mispl_sdk_abi_version(void) {
    return MISPL_SDK_ABI_VERSION;
}

int mispl_value_type(const MisplValue* value) {
    return value ? value->kind : MISPL_VALUE_UNKNOWN;
}

int mispl_value_is_kind(const MisplValue* value, int type) {
    return value && value->kind == type;
}

int64_t mispl_value_get_int(const MisplValue* value) {
    return (value && value->kind == MISPL_INT) ? value->v.i : 0;
}

double mispl_value_get_float(const MisplValue* value) {
    return (value && value->kind == MISPL_FLOAT) ? value->v.f : 0.0;
}

int32_t mispl_value_get_bool(const MisplValue* value) {
    return value ? (value->kind == MISPL_BOOL ? (value->v.i ? 1 : 0) : 0) : 0;
}

const char* mispl_value_get_string(const MisplValue* value) {
    return value ? val_to_cstr((MisplValue*)value) : "";
}

int mispl_value_to_int(const MisplValue* value, int64_t* out) {
    if (!out) return 0;
    *out = 0;
    return value ? val_to_int((MisplValue*)value, out) : 0;
}

int mispl_value_to_double(const MisplValue* value, double* out) {
    if (!out) return 0;
    *out = 0.0;
    return value ? val_to_double((MisplValue*)value, out) : 0;
}

MisplValue* mispl_string_new_len(const char* value, size_t length) {
    MisplValue* result = alloc_value();
    result->kind = MISPL_STRING;
    result->v.s = mispl_strndup(value ? value : "", length);
    return result;
}

MisplValue* mispl_bytes_new(const void* data, size_t length) {
    return make_bytes(data, length);
}

const void* mispl_bytes_data(const MisplValue* value) {
    if (!value || value->kind != MISPL_BINARY || !value->v.p) return NULL;
    const MisplBytes* bytes = (const MisplBytes*)value->v.p;
    return bytes->data;
}

size_t mispl_bytes_length(const MisplValue* value) {
    if (!value || value->kind != MISPL_BINARY || !value->v.p) return 0;
    const MisplBytes* bytes = (const MisplBytes*)value->v.p;
    return bytes->len;
}

size_t mispl_array_length(const MisplValue* value) {
    const MisplArray* array = as_array((MisplValue*)value);
    return array ? array->len : 0;
}

MisplValue* mispl_array_get(const MisplValue* value, size_t index) {
    const MisplArray* array = as_array((MisplValue*)value);
    if (!array || index >= array->len) return NULL;
    return array->items[index];
}

int mispl_array_push(MisplValue* arrayValue, MisplValue* item) {
    MisplArray* array = as_array(arrayValue);
    if (!array) return 0;
    array_push_raw(array, item);
    return 1;
}

size_t mispl_dict_length(const MisplValue* value) {
    const MisplDict* dict = as_dict((MisplValue*)value);
    return dict ? dict->len : 0;
}

const char* mispl_dict_key(const MisplValue* value, size_t index) {
    const MisplDict* dict = as_dict((MisplValue*)value);
    if (!dict || index >= dict->len) return NULL;
    return dict->keys[index];
}

MisplValue* mispl_dict_value(const MisplValue* value, size_t index) {
    const MisplDict* dict = as_dict((MisplValue*)value);
    if (!dict || index >= dict->len) return NULL;
    return dict->values[index];
}

MisplValue* mispl_dict_get(const MisplValue* dictValue, const char* key) {
    MisplDict* dict = as_dict((MisplValue*)dictValue);
    if (!dict) return NULL;
    int index = dict_find(dict, key ? key : "");
    return index >= 0 ? dict->values[index] : NULL;
}

int mispl_dict_set(MisplValue* dictValue, const char* key, MisplValue* value) {
    MisplDict* dict = as_dict(dictValue);
    if (!dict) return 0;
    dict_set_raw(dict, key ? key : "", value ? value : mispl_unknown());
    return 1;
}

#define MISPL_MAX_NATIVE_FUNCTIONS 256

typedef struct {
    char name[64];
    MisplNativeFn fn;
} MisplNativeEntry;

/* Registre global de code : les pointeurs de fonctions ne sont pas des
   valeurs MISPL et n'ont pas à être collectés par le GC. */
static MisplNativeEntry g_native_registry[MISPL_MAX_NATIVE_FUNCTIONS];
static int g_native_count = 0;

int mispl_register_native(const char* name, MisplNativeFn fn) {
    if (!name || !fn || name[0] == '\0') return -1;
    for (int i = 0; i < g_native_count; i++) {
        if (mispl_stricmp(g_native_registry[i].name, name) == 0) return -2;
    }
    if (g_native_count >= MISPL_MAX_NATIVE_FUNCTIONS) return -3;
    size_t len = strlen(name);
    if (len >= sizeof(g_native_registry[g_native_count].name)) len = sizeof(g_native_registry[0].name) - 1;
    memcpy(g_native_registry[g_native_count].name, name, len);
    g_native_registry[g_native_count].name[len] = '\0';
    g_native_registry[g_native_count].fn = fn;
    g_native_count++;
    return 0;
}

MisplNativeFn mispl_native_lookup(const char* name) {
    if (!name) return NULL;
    for (int i = 0; i < g_native_count; i++) {
        if (mispl_stricmp(g_native_registry[i].name, name) == 0) {
            return g_native_registry[i].fn;
        }
    }
    return NULL;
}

/* ---- JSON ---------------------------------------------------------------- */

typedef struct {
    const char* p;
    int ok;
    int depth;
} JsonParser;

static void json_skip_ws(JsonParser* jp) {
    while (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\r' || *jp->p == '\n') jp->p++;
}

static MisplValue* json_parse_value(JsonParser* jp);

static char* json_parse_string_alloc(JsonParser* jp) {
    if (*jp->p != '"') { jp->ok = 0; return NULL; }
    jp->p++;
    MisplBuf b;
    mbuf_init(&b);
    while (*jp->p && *jp->p != '"') {
        unsigned char c = (unsigned char)*jp->p++;
        if (c < 0x20) { jp->ok = 0; mbuf_free(&b); return NULL; }
        if (c != '\\') { mbuf_putc(&b, (char)c); continue; }
        char esc = *jp->p++;
        switch (esc) {
            case '"': mbuf_putc(&b, '"'); break;
            case '\\': mbuf_putc(&b, '\\'); break;
            case '/': mbuf_putc(&b, '/'); break;
            case 'b': mbuf_putc(&b, '\b'); break;
            case 'f': mbuf_putc(&b, '\f'); break;
            case 'n': mbuf_putc(&b, '\n'); break;
            case 'r': mbuf_putc(&b, '\r'); break;
            case 't': mbuf_putc(&b, '\t'); break;
            case 'u': {
                unsigned cp = 0;
                for (int i = 0; i < 4; i++) {
                    int h = hex_nibble((unsigned char)*jp->p++);
                    if (h < 0) { jp->ok = 0; mbuf_free(&b); return NULL; }
                    cp = (cp << 4) | (unsigned)h;
                }
                if (cp >= 0xD800 && cp <= 0xDBFF && jp->p[0] == '\\' && jp->p[1] == 'u') {
                    jp->p += 2;
                    unsigned lo = 0;
                    for (int i = 0; i < 4; i++) {
                        int h = hex_nibble((unsigned char)*jp->p++);
                        if (h < 0) { jp->ok = 0; mbuf_free(&b); return NULL; }
                        lo = (lo << 4) | (unsigned)h;
                    }
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                }
                if (cp <= 0x7F) mbuf_putc(&b, (char)cp);
                else if (cp <= 0x7FF) {
                    mbuf_putc(&b, (char)(0xC0 | (cp >> 6)));
                    mbuf_putc(&b, (char)(0x80 | (cp & 0x3F)));
                } else if (cp <= 0xFFFF) {
                    mbuf_putc(&b, (char)(0xE0 | (cp >> 12)));
                    mbuf_putc(&b, (char)(0x80 | ((cp >> 6) & 0x3F)));
                    mbuf_putc(&b, (char)(0x80 | (cp & 0x3F)));
                } else {
                    mbuf_putc(&b, (char)(0xF0 | (cp >> 18)));
                    mbuf_putc(&b, (char)(0x80 | ((cp >> 12) & 0x3F)));
                    mbuf_putc(&b, (char)(0x80 | ((cp >> 6) & 0x3F)));
                    mbuf_putc(&b, (char)(0x80 | (cp & 0x3F)));
                }
                break;
            }
            default: jp->ok = 0; mbuf_free(&b); return NULL;
        }
    }
    if (*jp->p != '"') { jp->ok = 0; mbuf_free(&b); return NULL; }
    jp->p++;
    char* out = mbuf_take(&b);
    return out;
}

static MisplValue* json_parse_value(JsonParser* jp) {
    if (++jp->depth > 256) { jp->ok = 0; return mispl_unknown(); }
    json_skip_ws(jp);
    char c = *jp->p;
    MisplValue* result = mispl_unknown();
    if (c == '"') {
        char* text = json_parse_string_alloc(jp);
        if (jp->ok) {
            result = mispl_str(text);
        }
        free(text);
    } else if (c == '{') {
        jp->p++;
        result = make_empty_dict();
        json_skip_ws(jp);
        if (*jp->p == '}') {
            jp->p++;
        } else {
            for (;;) {
                json_skip_ws(jp);
                char* key = json_parse_string_alloc(jp);
                if (!jp->ok) { free(key); break; }
                json_skip_ws(jp);
                if (*jp->p != ':') { jp->ok = 0; free(key); break; }
                jp->p++;
                MisplValue* val = json_parse_value(jp);
                if (!jp->ok) { free(key); break; }
                dict_set_raw(as_dict(result), key, val);
                free(key);
                json_skip_ws(jp);
                if (*jp->p == ',') { jp->p++; continue; }
                if (*jp->p == '}') { jp->p++; break; }
                jp->ok = 0;
                break;
            }
        }
    } else if (c == '[') {
        jp->p++;
        result = make_empty_array();
        MisplArray* a = as_array(result);
        json_skip_ws(jp);
        if (*jp->p == ']') {
            jp->p++;
        } else {
            for (;;) {
                MisplValue* val = json_parse_value(jp);
                if (!jp->ok) break;
                array_push_raw(a, val);
                json_skip_ws(jp);
                if (*jp->p == ',') { jp->p++; continue; }
                if (*jp->p == ']') { jp->p++; break; }
                jp->ok = 0;
                break;
            }
        }
    } else if (strncmp(jp->p, "true", 4) == 0) {
        jp->p += 4;
        result = mispl_bool(1);
    } else if (strncmp(jp->p, "false", 5) == 0) {
        jp->p += 5;
        result = mispl_bool(0);
    } else if (strncmp(jp->p, "null", 4) == 0) {
        jp->p += 4;
        result = mispl_null();
    } else if (c == '-' || (c >= '0' && c <= '9')) {
        const char* start = jp->p;
        if (*jp->p == '-') jp->p++;
        if (!isdigit((unsigned char)*jp->p)) { jp->ok = 0; jp->depth--; return mispl_unknown(); }
        while (isdigit((unsigned char)*jp->p)) jp->p++;
        int is_float = 0;
        if (*jp->p == '.') {
            is_float = 1;
            jp->p++;
            if (!isdigit((unsigned char)*jp->p)) { jp->ok = 0; jp->depth--; return mispl_unknown(); }
            while (isdigit((unsigned char)*jp->p)) jp->p++;
        }
        if (*jp->p == 'e' || *jp->p == 'E') {
            is_float = 1;
            jp->p++;
            if (*jp->p == '+' || *jp->p == '-') jp->p++;
            if (!isdigit((unsigned char)*jp->p)) { jp->ok = 0; jp->depth--; return mispl_unknown(); }
            while (isdigit((unsigned char)*jp->p)) jp->p++;
        }
        char* token = mispl_strndup(start, (size_t)(jp->p - start));
        if (is_float) result = mispl_float(strtod(token, NULL));
        else {
            errno = 0;
            char* end = NULL;
            long long x = strtoll(token, &end, 10);
            if (errno == ERANGE) result = mispl_float(strtod(token, NULL));
            else result = mispl_int((int64_t)x);
        }
    } else {
        jp->ok = 0;
    }
    jp->depth--;
    return result;
}

static void json_escape(MisplBuf* b, const char* s) {
    mbuf_putc(b, '"');
    for (const unsigned char* p = (const unsigned char*)(s ? s : ""); *p; p++) {
        switch (*p) {
            case '"': mbuf_append(b, "\\\""); break;
            case '\\': mbuf_append(b, "\\\\"); break;
            case '\b': mbuf_append(b, "\\b"); break;
            case '\f': mbuf_append(b, "\\f"); break;
            case '\n': mbuf_append(b, "\\n"); break;
            case '\r': mbuf_append(b, "\\r"); break;
            case '\t': mbuf_append(b, "\\t"); break;
            default:
                if (*p < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)*p);
                    mbuf_append(b, buf);
                } else {
                    mbuf_putc(b, (char)*p);
                }
                break;
        }
    }
    mbuf_putc(b, '"');
}

static void json_write_indent(MisplBuf* b, int pretty, int depth) {
    if (!pretty) return;
    mbuf_putc(b, '\n');
    for (int i = 0; i < depth; i++) mbuf_append(b, "  ");
}

static void json_write_value(MisplBuf* b, MisplValue* v, int pretty, int depth) {
    if (!v || v->kind == MISPL_UNKNOWN || v->kind == MISPL_NULL) {
        mbuf_append(b, "null");
        return;
    }
    switch (v->kind) {
        case MISPL_INT: {
            char buf[64];
            snprintf(buf, sizeof(buf), "%lld", (long long)v->v.i);
            mbuf_append(b, buf);
            break;
        }
        case MISPL_FLOAT: {
            if (!isfinite(v->v.f)) { mbuf_append(b, "null"); break; }
            char buf[128];
            snprintf(buf, sizeof(buf), "%.15g", v->v.f);
            mbuf_append(b, buf);
            break;
        }
        case MISPL_BOOL:
            mbuf_append(b, v->v.i ? "true" : "false");
            break;
        case MISPL_STRING:
            json_escape(b, v->v.s ? v->v.s : "");
            break;
        case MISPL_DECIMAL:
        case MISPL_DATE:
        case MISPL_DATETIME:
            if (v->kind == MISPL_DECIMAL) {
                mbuf_append(b, val_to_cstr(v));
            } else {
                json_escape(b, val_to_cstr(v));
            }
            break;
        case MISPL_BINARY: {
            MisplBytes* by = (MisplBytes*)v->v.p;
            char* b64 = base64_encode_alloc(by ? by->data : NULL, by ? by->len : 0);
            json_escape(b, b64);
            break;
        }
        case MISPL_ARRAY: {
            MisplArray* a = as_array(v);
            mbuf_putc(b, '[');
            for (size_t i = 0; a && i < a->len; i++) {
                if (i > 0) mbuf_putc(b, ',');
                json_write_indent(b, pretty, depth + 1);
                json_write_value(b, a->items[i], pretty, depth + 1);
            }
            if (pretty && a && a->len > 0) json_write_indent(b, pretty, depth);
            mbuf_putc(b, ']');
            break;
        }
        case MISPL_DICT: {
            MisplDict* d = as_dict(v);
            mbuf_putc(b, '{');
            for (size_t i = 0; d && i < d->len; i++) {
                if (i > 0) mbuf_putc(b, ',');
                json_write_indent(b, pretty, depth + 1);
                json_escape(b, d->keys[i]);
                mbuf_append(b, pretty ? ": " : ":");
                json_write_value(b, d->values[i], pretty, depth + 1);
            }
            if (pretty && d && d->len > 0) json_write_indent(b, pretty, depth);
            mbuf_putc(b, '}');
            break;
        }
        default:
            mbuf_append(b, "null");
            break;
    }
}

static MisplValue* fn_json_parse(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0] || argv[0]->kind == MISPL_UNKNOWN) return mispl_unknown();
    JsonParser jp;
    jp.p = val_to_cstr(argv[0]);
    jp.ok = 1;
    jp.depth = 0;
    MisplValue* v = json_parse_value(&jp);
    if (!jp.ok) return mispl_unknown();
    json_skip_ws(&jp);
    if (*jp.p != '\0') return mispl_unknown();
    return v;
}

static MisplValue* fn_json_stringify(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_str("null");
    int pretty = argc >= 2 && mispl_is_true(argv[1]);
    MisplBuf b;
    mbuf_init(&b);
    json_write_value(&b, argv[0], pretty, 0);
    return mbuf_to_value(&b);
}

/* ---- Decimal builtins ---------------------------------------------------- */

static MisplValue* fn_decimal_ctor(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return dec_make(0, 0);
    int64_t units = 0;
    int32_t scale = 0;
    if (!dec_from_value(argv[0], &units, &scale)) return mispl_unknown();
    if (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN) {
        int64_t target = 0;
        if (!val_to_int(argv[1], &target) || target < 0 || target > 18) return mispl_unknown();
        scale = (int32_t)target;
        if (argv[0]->kind == MISPL_DECIMAL) {
            MisplDecimal* d = (MisplDecimal*)argv[0]->v.p;
            units = dec_rescale_units(d ? d->units : units, d ? d->scale : 0, scale);
        } else if (argv[0]->kind == MISPL_INT) {
            units = (int64_t)((__int128)units * pow10_i128(scale));
        } else {
            char buf[128];
            double dv = 0.0;
            if (val_to_double(argv[0], &dv)) {
                snprintf(buf, sizeof(buf), "%.*f", (int)scale, dv);
                if (!dec_parse_str(buf, &units, &scale)) return mispl_unknown();
            }
        }
    }
    return dec_make(units, scale);
}

static MisplValue* fn_decimal_round(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0]) return mispl_unknown();
    int64_t target = 0;
    if (!val_to_int(argv[1], &target) || target < 0 || target > 18) return mispl_unknown();
    int64_t units = 0; int32_t scale = 0;
    if (!dec_from_value(argv[0], &units, &scale)) return mispl_unknown();
    return dec_make(dec_rescale_units(units, scale, (int32_t)target), (int32_t)target);
}

static MisplValue* fn_decimal_field(int32_t argc, MisplValue** argv, int which) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    int64_t units = 0; int32_t scale = 0;
    if (!dec_from_value(argv[0], &units, &scale)) return mispl_unknown();
    if (which == 0) return dec_make(units < 0 ? -units : units, scale);
    if (which == 1) return mispl_int(scale);
    return mispl_str(dec_format_alloc(units, scale));
}

/* ---- Date / DateTime builtins ------------------------------------------- */

static MisplValue* fn_date_ctor(int32_t argc, MisplValue** argv, int want_time) {
    int64_t epoch = 0;
    int has_time = want_time;
    if (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) {
        if (argv[0]->kind == MISPL_DATE || argv[0]->kind == MISPL_DATETIME) {
            epoch = argv[0]->v.i;
            has_time = want_time ? 1 : 0;
            if (!want_time) epoch -= (epoch % 86400 + 86400) % 86400;
        } else if (argv[0]->kind == MISPL_STRING) {
            if (!parse_date_text(val_to_cstr(argv[0]), &epoch, &has_time)) return mispl_unknown();
            if (!want_time) {
                has_time = 0;
                epoch -= (epoch % 86400 + 86400) % 86400;
            } else {
                has_time = 1;
            }
        } else if (argv[0]->kind == MISPL_INT) {
            if (argc >= 3) {
                int y = (int)argv[0]->v.i;
                int64_t mo = 1, d = 1;
                if (!val_to_int(argv[1], &mo) || !val_to_int(argv[2], &d)) return mispl_unknown();
                epoch = days_from_civil(y, (unsigned)mo, (unsigned)d) * 86400LL;
                if (want_time && argc >= 6) {
                    int64_t hh = 0, mi = 0, ss = 0;
                    val_to_int(argv[3], &hh); val_to_int(argv[4], &mi); val_to_int(argv[5], &ss);
                    epoch += hh * 3600 + mi * 60 + ss;
                }
            } else {
                epoch = argv[0]->v.i;
            }
        } else {
            return mispl_unknown();
        }
    } else {
        epoch = (int64_t)time(NULL);
        if (!want_time) epoch -= (epoch % 86400 + 86400) % 86400;
    }
    return make_date_value(epoch, has_time);
}

static int unit_seconds(const char* unit) {
    if (mispl_stricmp(unit, "seconds") == 0 || mispl_stricmp(unit, "second") == 0 ||
        mispl_stricmp(unit, "s") == 0 || strcmp(unit, "secondes") == 0) return 1;
    if (mispl_stricmp(unit, "minutes") == 0 || mispl_stricmp(unit, "minute") == 0 ||
        mispl_stricmp(unit, "m") == 0) return 60;
    if (mispl_stricmp(unit, "hours") == 0 || mispl_stricmp(unit, "hour") == 0 ||
        mispl_stricmp(unit, "h") == 0) return 3600;
    if (mispl_stricmp(unit, "days") == 0 || mispl_stricmp(unit, "day") == 0 ||
        mispl_stricmp(unit, "d") == 0) return 86400;
    return 0;
}

static MisplValue* fn_date_add(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv[0] || !argv[1] || !argv[2]) return mispl_unknown();
    int64_t epoch = 0;
    int want_time = 0;
    if (argv[0]->kind == MISPL_DATE) { epoch = argv[0]->v.i; want_time = 0; }
    else if (argv[0]->kind == MISPL_DATETIME) { epoch = argv[0]->v.i; want_time = 1; }
    else if (argv[0]->kind == MISPL_STRING) {
        if (!parse_date_text(val_to_cstr(argv[0]), &epoch, &want_time)) return mispl_unknown();
    } else return mispl_unknown();
    int64_t amount = 0;
    if (!val_to_int(argv[1], &amount)) return mispl_unknown();
    const char* unit = val_to_cstr(argv[2]);
    if (mispl_stricmp(unit, "years") == 0 || mispl_stricmp(unit, "year") == 0 ||
        mispl_stricmp(unit, "months") == 0 || mispl_stricmp(unit, "month") == 0) {
        int64_t days = epoch / 86400;
        int64_t secs = epoch % 86400; if (secs < 0) { secs += 86400; days--; }
        int y; unsigned m, d;
        civil_from_days(days, &y, &m, &d);
        int add_months = (int)amount * ((mispl_stricmp(unit, "years") == 0 || mispl_stricmp(unit, "year") == 0) ? 12 : 1);
        int total = y * 12 + (int)m - 1 + add_months;
        int ny = total >= 0 ? total / 12 : (total - 11) / 12;
        int nm = total - ny * 12 + 1;
        static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        int maxd = mdays[nm - 1];
        if (nm == 2 && ((ny % 4 == 0 && ny % 100 != 0) || ny % 400 == 0)) maxd = 29;
        if ((int)d > maxd) d = (unsigned)maxd;
        int64_t ne = days_from_civil(ny, (unsigned)nm, d) * 86400LL + secs;
        return make_date_value(ne, want_time);
    }
    int us = unit_seconds(unit);
    if (!us) return mispl_unknown();
    epoch += amount * us;
    if (!want_time) epoch -= (epoch % 86400 + 86400) % 86400;
    return make_date_value(epoch, want_time);
}

static MisplValue* fn_date_diff(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_unknown();
    int64_t ea = 0, eb = 0;
    if (argv[0]->kind != MISPL_DATE && argv[0]->kind != MISPL_DATETIME && argv[0]->kind != MISPL_INT) return mispl_unknown();
    if (argv[1]->kind != MISPL_DATE && argv[1]->kind != MISPL_DATETIME && argv[1]->kind != MISPL_INT) return mispl_unknown();
    ea = argv[0]->v.i; eb = argv[1]->v.i;
    int us = 86400;
    if (argc >= 3 && argv[2]) us = unit_seconds(val_to_cstr(argv[2]));
    if (!us) return mispl_unknown();
    return mispl_int((ea - eb) / us);
}

static MisplValue* fn_date_part(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1]) return mispl_unknown();
    int64_t epoch = 0;
    if (argv[0]->kind == MISPL_DATE || argv[0]->kind == MISPL_DATETIME) epoch = argv[0]->v.i;
    else if (argv[0]->kind == MISPL_STRING) {
        int ht = 0;
        if (!parse_date_text(val_to_cstr(argv[0]), &epoch, &ht)) return mispl_unknown();
    } else return mispl_unknown();
    int64_t days = epoch / 86400;
    int64_t secs = epoch % 86400;
    if (secs < 0) { secs += 86400; days--; }
    int y; unsigned m, d;
    civil_from_days(days, &y, &m, &d);
    const char* part = val_to_cstr(argv[1]);
    if (mispl_stricmp(part, "year") == 0 || mispl_stricmp(part, "yyyy") == 0) return mispl_int(y);
    if (mispl_stricmp(part, "month") == 0 || mispl_stricmp(part, "mm") == 0) return mispl_int(m);
    if (mispl_stricmp(part, "day") == 0 || mispl_stricmp(part, "dd") == 0) return mispl_int(d);
    if (mispl_stricmp(part, "hour") == 0 || mispl_stricmp(part, "hh") == 0) return mispl_int(secs / 3600);
    if (mispl_stricmp(part, "minute") == 0 || mispl_stricmp(part, "mi") == 0) return mispl_int((secs % 3600) / 60);
    if (mispl_stricmp(part, "second") == 0 || mispl_stricmp(part, "ss") == 0) return mispl_int(secs % 60);
    if (mispl_stricmp(part, "weekday") == 0) return mispl_int((int)((days + 4) % 7 + 7) % 7);
    return mispl_unknown();
}

/* ---- Binary / bytes builtins -------------------------------------------- */

static MisplValue* fn_bytes_ctor(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return make_bytes("", 0);
    MisplValue* v = argv[0];
    if (v->kind == MISPL_BINARY) {
        MisplBytes* b = (MisplBytes*)v->v.p;
        return make_bytes(b ? b->data : NULL, b ? b->len : 0);
    }
    if (v->kind == MISPL_STRING) {
        const char* str = val_to_cstr(v);
        return make_bytes(str, strlen(str));
    }
    if (v->kind == MISPL_ARRAY) {
        MisplArray* a = as_array(v);
        size_t len = a ? a->len : 0;
        unsigned char* tmp = (unsigned char*)mispl_malloc(len + 1);
        for (size_t i = 0; i < len; i++) {
            int64_t x = 0;
            if (!val_to_int(a->items[i], &x)) x = 0;
            tmp[i] = (unsigned char)(x & 0xFF);
        }
        MisplValue* r = make_bytes(tmp, len);
        return r;
    }
    return mispl_unknown();
}

static MisplValue* fn_bytes_convert(int32_t argc, MisplValue** argv, int which) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    if (which == 4 || which == 5) { /* encode arbitrary text/bytes as base64/hex */
        if (argv[0]->kind == MISPL_STRING) {
            const char* s = val_to_cstr(argv[0]);
            if (which == 4) return mispl_str(base64_encode_alloc((const unsigned char*)s, strlen(s)));
            return mispl_str(hex_encode_alloc((const unsigned char*)s, strlen(s)));
        }
        if (argv[0]->kind == MISPL_BINARY) {
            MisplBytes* b = (MisplBytes*)argv[0]->v.p;
            if (which == 4) return mispl_str(base64_encode_alloc(b ? b->data : NULL, b ? b->len : 0));
            return mispl_str(hex_encode_alloc(b ? b->data : NULL, b ? b->len : 0));
        }
        return mispl_unknown();
    }
    if (argv[0]->kind != MISPL_BINARY) return mispl_unknown();
    MisplBytes* b = (MisplBytes*)argv[0]->v.p;
    if (which == 0) return mispl_str(bytes_text_alloc(b ? b->data : NULL, b ? b->len : 0));
    if (which == 1) return mispl_int(b ? (int64_t)b->len : 0);
    if (which == 2) { /* to array */
        MisplValue* arr = make_empty_array();
        MisplArray* a = as_array(arr);
        for (size_t i = 0; b && i < b->len; i++) array_push_raw(a, mispl_int((int64_t)b->data[i]));
        return arr;
    }
    if (which == 3) { /* clone */
        return make_bytes(b ? b->data : NULL, b ? b->len : 0);
    }
    if (which == 6) { /* decode base64 -> bytes? handled separately */ return mispl_unknown(); }
    return mispl_unknown();
}

static MisplValue* fn_bytes_decode_text(const char* text, int base64) {
    if (base64) {
        size_t len = 0;
        unsigned char* data = base64_decode_alloc(text, &len);
        return make_bytes(data, len);
    }
    size_t n = text ? strlen(text) : 0;
    unsigned char* data = (unsigned char*)mispl_malloc(n / 2 + 1);
    size_t j = 0;
    for (size_t i = 0; i + 1 < n; i += 2) {
        int hi = hex_nibble((unsigned char)text[i]);
        int lo = hex_nibble((unsigned char)text[i + 1]);
        if (hi < 0 || lo < 0) return mispl_unknown();
        data[j++] = (unsigned char)((hi << 4) | lo);
    }
    return make_bytes(data, j);
}

static MisplValue* fn_bytes_get(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || !argv[1] || argv[0]->kind != MISPL_BINARY) return mispl_unknown();
    MisplBytes* b = (MisplBytes*)argv[0]->v.p;
    int64_t idx = 0;
    if (!val_to_int(argv[1], &idx)) return mispl_unknown();
    if (!b) return mispl_unknown();
    if (idx < 0) idx += (int64_t)b->len;
    if (idx < 0 || (size_t)idx >= b->len) return mispl_unknown();
    return mispl_int((int64_t)b->data[idx]);
}

static MisplValue* fn_bytes_slice(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_BINARY) return mispl_unknown();
    MisplBytes* b = (MisplBytes*)argv[0]->v.p;
    if (!b) return mispl_unknown();
    int64_t start = 0, end = (int64_t)b->len;
    if (!val_to_int(argv[1], &start)) return mispl_unknown();
    if (argc >= 3 && argv[2] && argv[2]->kind != MISPL_UNKNOWN && !val_to_int(argv[2], &end)) return mispl_unknown();
    if (start < 0) start += (int64_t)b->len;
    if (end < 0) end += (int64_t)b->len;
    if (start < 0) start = 0;
    if (end < 0) end = 0;
    if ((size_t)start > b->len) start = (int64_t)b->len;
    if ((size_t)end > b->len) end = (int64_t)b->len;
    if (end < start) end = start;
    return make_bytes(b->data + start, (size_t)(end - start));
}

static MisplValue* fn_bytes_concat(int32_t argc, MisplValue** argv) {
    MisplBuf b;
    mbuf_init(&b);
    for (int32_t i = 0; i < argc; i++) {
        if (!argv[i]) continue;
        if (argv[i]->kind == MISPL_BINARY) {
            MisplBytes* by = (MisplBytes*)argv[i]->v.p;
            if (by && by->len) mbuf_append_n(&b, (const char*)by->data, by->len);
        } else if (argv[i]->kind == MISPL_STRING) {
            const char* s = val_to_cstr(argv[i]);
            mbuf_append(&b, s);
        } else if (argv[i]->kind == MISPL_ARRAY) {
            MisplArray* a = as_array(argv[i]);
            for (size_t k = 0; a && k < a->len; k++) {
                int64_t x = 0;
                if (val_to_int(a->items[k], &x)) {
                    char c = (char)(x & 0xFF);
                    mbuf_append_n(&b, &c, 1);
                }
            }
        }
    }
    MisplValue* r = make_bytes(b.data, b.len);
    mbuf_free(&b);
    return r;
}

/* ---- Array callbacks ----------------------------------------------------- */

static int is_callable_value(MisplValue* v) {
    return v && v->kind == MISPL_FUNCTION;
}

static MisplValue* invoke_callback(MisplValue* fn, int32_t argc, MisplValue** argv) {
    return mispl_call_value(fn, argc, argv);
}

static MisplValue* fn_array_map(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY || !is_callable_value(argv[1])) {
        return mispl_unknown();
    }
    MisplArray* a = as_array(argv[0]);
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    for (size_t i = 0; i < a->len; i++) {
        MisplValue* callArgs[2] = { a->items[i], mispl_int((int64_t)i) };
        MisplValue* mapped = invoke_callback(argv[1], 2, callArgs);
        array_push_raw(out, mapped);
    }
    return result;
}

static MisplValue* fn_array_filter(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY || !is_callable_value(argv[1])) {
        return mispl_unknown();
    }
    MisplArray* a = as_array(argv[0]);
    MisplValue* result = make_empty_array();
    MisplArray* out = as_array(result);
    for (size_t i = 0; i < a->len; i++) {
        MisplValue* callArgs[2] = { a->items[i], mispl_int((int64_t)i) };
        MisplValue* keep = invoke_callback(argv[1], 2, callArgs);
        if (mispl_is_true(keep)) array_push_raw(out, a->items[i]);
    }
    return result;
}

static MisplValue* fn_array_reduce(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv[0] || argv[0]->kind != MISPL_ARRAY || !is_callable_value(argv[1])) {
        return mispl_unknown();
    }
    MisplArray* a = as_array(argv[0]);
    MisplValue* acc = (argc >= 3 && argv[2]) ? argv[2] : mispl_unknown();
    for (size_t i = 0; i < a->len; i++) {
        MisplValue* callArgs[3] = { acc, a->items[i], mispl_int((int64_t)i) };
        acc = invoke_callback(argv[1], 3, callArgs);
    }
    return acc;
}

static MisplValue* fn_apply(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    return mispl_call_value(argv[0], argc > 1 ? argc - 1 : 0, argc > 1 ? argv + 1 : NULL);
}

/* ---- Memory / GC diagnostics -------------------------------------------- */

static MisplValue* fn_gc(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_int((int64_t)mispl_gc_collect());
}

static MisplValue* fn_memory_stats(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    MisplValue* info = make_empty_dict();
    MisplDict* d = as_dict(info);
    dict_set_raw(d, "Allocated", mispl_int((int64_t)g_gc_bytes));
    dict_set_raw(d, "Threshold", mispl_int((int64_t)g_gc_threshold));
    dict_set_raw(d, "Collections", mispl_int((int64_t)g_gc_collections));
    size_t blocks = 0;
    for (GCBlock* b = g_gc_blocks; b; b = b->next) blocks++;
    dict_set_raw(d, "Blocks", mispl_int((int64_t)blocks));
    return info;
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
    int is_date_value = 0;
    if (argc >= 1 && argv[0]) {
        if (argv[0]->kind == MISPL_DATE || argv[0]->kind == MISPL_DATETIME) {
            t = (time_t)argv[0]->v.i;
            is_date_value = 1;
        } else {
            int64_t ts = 0;
            if (val_to_int(argv[0], &ts) && ts > 0) {
                t = (time_t)ts;
            }
        }
    }
    if (is_date_value && !(argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)) {
        return mispl_str(date_format_iso((int64_t)t, argv[0]->kind == MISPL_DATETIME));
    }
    const char* fmt = (argc >= 2 && argv[1] && argv[1]->kind != MISPL_UNKNOWN)
                      ? val_to_cstr(argv[1])
                      : "%Y-%m-%d";
    /* Les types DATE/DATETIME natifs stockent un epoch UTC ; les anciens
       timestamps numériques conservent l'interprétation locale historique. */
    struct tm* tm_info = is_date_value ? gmtime(&t) : localtime(&t);
    char buf[256];
    if (!tm_info || strftime(buf, sizeof(buf), fmt, tm_info) == 0) {
        return mispl_str("");
    }
    return mispl_str(buf);
}

static MisplValue* builtin_impl_0(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_lookup(argc, argv);
}
static MisplValue* builtin_impl_1(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_entry(argc, argv);
}
static MisplValue* builtin_impl_2(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_numentries(argc, argv);
}
static MisplValue* builtin_impl_3(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_removeentry(argc, argv);
}
static MisplValue* builtin_impl_4(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return (argc >= 1 && argv[0] && argv[0]->kind != MISPL_UNKNOWN) ? mispl_str(val_to_cstr(argv[0])) : mispl_str("");
}
static MisplValue* builtin_impl_5(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_chr(argc, argv);
}
static MisplValue* builtin_impl_6(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_substr(argc, argv);
}
static MisplValue* builtin_impl_7(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_index(argc, argv);
}
static MisplValue* builtin_impl_8(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_replace(argc, argv);
}
static MisplValue* builtin_impl_9(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trim(argc, argv);
}
static MisplValue* builtin_impl_10(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_upper(argc, argv);
}
static MisplValue* builtin_impl_11(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_lower(argc, argv);
}
static MisplValue* builtin_impl_12(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_len(argc, argv);
}
static MisplValue* builtin_impl_13(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_type_of(argc, argv);
}
static MisplValue* builtin_impl_14(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_message(argc, argv, 1);
}
static MisplValue* builtin_impl_15(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_message(argc, argv, 0);
}
static MisplValue* builtin_impl_16(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    int64_t x = 0;
    return (argc >= 1 && val_to_int(argv[0], &x)) ? mispl_int(x) : mispl_unknown();
}
static MisplValue* builtin_impl_17(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    double d = 0.0;
    return (argc >= 1 && val_to_double(argv[0], &d)) ? mispl_float(d) : mispl_unknown();
}
static MisplValue* builtin_impl_18(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return (argc >= 1) ? mispl_str(val_to_cstr(argv[0])) : mispl_str("");
}
static MisplValue* builtin_impl_19(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    double d = 0.0;
    if (argc < 1 || !val_to_double(argv[0], &d)) return mispl_str("");
    char buf[128];
    snprintf(buf, sizeof(buf), "%.2f", d);
    return mispl_str(buf);
}
static MisplValue* builtin_impl_20(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_int((int64_t)time(NULL));
}
static MisplValue* builtin_impl_21(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_date_format(argc, argv);
}
static MisplValue* builtin_impl_22(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return (argc >= 1 && argv[0]) ? argv[0] : mispl_unknown();
}
static MisplValue* builtin_impl_23(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return (argc >= 2 && argv[1]) ? mispl_str(val_to_cstr(argv[1])) : mispl_unknown();
}
static MisplValue* builtin_impl_24(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    MisplValue* u = mispl_ctx_get("CurrentUser");
    return u ? u : mispl_str("mispl-user");
}
static MisplValue* builtin_impl_25(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    if (argc >= 3) {
    MisplValue* a = mispl_ctx_get(val_to_cstr(argv[2]));
    if (a) return a;
    }
    return mispl_unknown();
}
static MisplValue* builtin_impl_26(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return (argc >= 1 && argv[0]) ? argv[0] : mispl_unknown();
}
static MisplValue* builtin_impl_27(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_abs(argc, argv);
}
static MisplValue* builtin_impl_28(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_sign(argc, argv);
}
static MisplValue* builtin_impl_29(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_minmax(argc, argv, 0);
}
static MisplValue* builtin_impl_30(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_minmax(argc, argv, 1);
}
static MisplValue* builtin_impl_31(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_clamp(argc, argv);
}
static MisplValue* builtin_impl_32(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_sqrt(argc, argv, 0);
}
static MisplValue* builtin_impl_33(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_sqrt(argc, argv, 1);
}
static MisplValue* builtin_impl_34(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_pow(argc, argv);
}
static MisplValue* builtin_impl_35(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_exp(argc, argv);
}
static MisplValue* builtin_impl_36(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_log(argc, argv, 0);
}
static MisplValue* builtin_impl_37(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_log(argc, argv, 1);
}
static MisplValue* builtin_impl_38(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_log(argc, argv, 2);
}
static MisplValue* builtin_impl_39(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 0);
}
static MisplValue* builtin_impl_40(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 1);
}
static MisplValue* builtin_impl_41(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 2);
}
static MisplValue* builtin_impl_42(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 3);
}
static MisplValue* builtin_impl_43(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 4);
}
static MisplValue* builtin_impl_44(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 5);
}
static MisplValue* builtin_impl_45(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 6);
}
static MisplValue* builtin_impl_46(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 7);
}
static MisplValue* builtin_impl_47(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 8);
}
static MisplValue* builtin_impl_48(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 9);
}
static MisplValue* builtin_impl_49(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 10);
}
static MisplValue* builtin_impl_50(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_trig(argc, argv, 11);
}
static MisplValue* builtin_impl_51(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_atan2(argc, argv);
}
static MisplValue* builtin_impl_52(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_hypot(argc, argv);
}
static MisplValue* builtin_impl_53(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_degrees(argc, argv, 0);
}
static MisplValue* builtin_impl_54(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_degrees(argc, argv, 1);
}
static MisplValue* builtin_impl_55(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_rounding(argc, argv, 0);
}
static MisplValue* builtin_impl_56(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_rounding(argc, argv, 1);
}
static MisplValue* builtin_impl_57(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_rounding(argc, argv, 2);
}
static MisplValue* builtin_impl_58(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_round(argc, argv);
}
static MisplValue* builtin_impl_59(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_frac(argc, argv);
}
static MisplValue* builtin_impl_60(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_mod(argc, argv);
}
static MisplValue* builtin_impl_61(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_float(3.14159265358979323846);
}
static MisplValue* builtin_impl_62(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_float(2.71828182845904523536);
}
static MisplValue* builtin_impl_63(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_factorial(argc, argv);
}
static MisplValue* builtin_impl_64(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_gcd(argc, argv);
}
static MisplValue* builtin_impl_65(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_lcm(argc, argv);
}
static MisplValue* builtin_impl_66(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_is_finite(argc, argv);
}
static MisplValue* builtin_impl_67(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_open(argc, argv);
}
static MisplValue* builtin_impl_68(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_close(argc, argv);
}
static MisplValue* builtin_impl_69(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_close_all(argc, argv);
}
static MisplValue* builtin_impl_70(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_read(argc, argv);
}
static MisplValue* builtin_impl_71(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_read_line(argc, argv);
}
static MisplValue* builtin_impl_72(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_eof(argc, argv);
}
static MisplValue* builtin_impl_73(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_read_all(argc, argv);
}
static MisplValue* builtin_impl_74(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_write(argc, argv, 0);
}
static MisplValue* builtin_impl_75(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_write(argc, argv, 1);
}
static MisplValue* builtin_impl_76(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_write_all(argc, argv, 0);
}
static MisplValue* builtin_impl_77(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_write_all(argc, argv, 1);
}
static MisplValue* builtin_impl_78(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_exists(argc, argv, 0);
}
static MisplValue* builtin_impl_79(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_exists(argc, argv, 1);
}
static MisplValue* builtin_impl_80(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_exists(argc, argv, 2);
}
static MisplValue* builtin_impl_81(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_size(argc, argv);
}
static MisplValue* builtin_impl_82(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_delete(argc, argv);
}
static MisplValue* builtin_impl_83(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_rename(argc, argv);
}
static MisplValue* builtin_impl_84(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_copy(argc, argv);
}
static MisplValue* builtin_impl_85(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_move(argc, argv);
}
static MisplValue* builtin_impl_86(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_mkdir(argc, argv);
}
static MisplValue* builtin_impl_87(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_mkdirs(argc, argv);
}
static MisplValue* builtin_impl_88(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_rmdir(argc, argv);
}
static MisplValue* builtin_impl_89(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_list(argc, argv);
}
static MisplValue* builtin_impl_90(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_seek(argc, argv, 0);
}
static MisplValue* builtin_impl_91(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_seek(argc, argv, 1);
}
static MisplValue* builtin_impl_92(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_seek(argc, argv, 2);
}
static MisplValue* builtin_impl_93(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_seek(argc, argv, 3);
}
static MisplValue* builtin_impl_94(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_path(argc, argv, 0);
}
static MisplValue* builtin_impl_95(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_path(argc, argv, 1);
}
static MisplValue* builtin_impl_96(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_path(argc, argv, 2);
}
static MisplValue* builtin_impl_97(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_file_path(argc, argv, 3);
}
static MisplValue* builtin_impl_98(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_str(g_last_error);
}
static MisplValue* builtin_impl_99(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_pad(argc, argv, 1);
}
static MisplValue* builtin_impl_100(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_pad(argc, argv, 0);
}
static MisplValue* builtin_impl_101(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_pad(argc, argv, 2);
}
static MisplValue* builtin_impl_102(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_wrap_text(argc, argv);
}
static MisplValue* builtin_impl_103(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_repeat_text(argc, argv);
}
static MisplValue* builtin_impl_104(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_rule(argc, argv);
}
static MisplValue* builtin_impl_105(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_box(argc, argv);
}
static MisplValue* builtin_impl_106(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_format_number(argc, argv);
}
static MisplValue* builtin_impl_107(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_newline();
}
static MisplValue* builtin_impl_108(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_clear_screen();
}
static MisplValue* builtin_impl_109(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_read_line(argc, argv);
}
static MisplValue* builtin_impl_110(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_make_array(argc, argv);
}
static MisplValue* builtin_impl_111(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_push(argc, argv);
}
static MisplValue* builtin_impl_112(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_pop(argc, argv);
}
static MisplValue* builtin_impl_113(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_get(argc, argv);
}
static MisplValue* builtin_impl_114(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_set(argc, argv);
}
static MisplValue* builtin_impl_115(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_insert(argc, argv);
}
static MisplValue* builtin_impl_116(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_remove_at(argc, argv);
}
static MisplValue* builtin_impl_117(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_remove(argc, argv);
}
static MisplValue* builtin_impl_118(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_clear(argc, argv);
}
static MisplValue* builtin_impl_119(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_contains(argc, argv);
}
static MisplValue* builtin_impl_120(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_index_of(argc, argv);
}
static MisplValue* builtin_impl_121(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_slice(argc, argv);
}
static MisplValue* builtin_impl_122(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_reverse(argc, argv);
}
static MisplValue* builtin_impl_123(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_sort(argc, argv);
}
static MisplValue* builtin_impl_124(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_copy(argc, argv);
}
static MisplValue* builtin_impl_125(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_join(argc, argv);
}
static MisplValue* builtin_impl_126(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_array_from_text(argc, argv);
}
static MisplValue* builtin_impl_127(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_len(argc, argv);
}
static MisplValue* builtin_impl_128(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_ARRAY ? 1 : 0);
}
static MisplValue* builtin_impl_129(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_make_dict(argc, argv);
}
static MisplValue* builtin_impl_130(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_get(argc, argv);
}
static MisplValue* builtin_impl_131(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_set(argc, argv);
}
static MisplValue* builtin_impl_132(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_has(argc, argv);
}
static MisplValue* builtin_impl_133(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_remove(argc, argv);
}
static MisplValue* builtin_impl_134(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_clear(argc, argv);
}
static MisplValue* builtin_impl_135(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_keys(argc, argv);
}
static MisplValue* builtin_impl_136(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_dict_values(argc, argv);
}
static MisplValue* builtin_impl_137(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_len(argc, argv);
}
static MisplValue* builtin_impl_138(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_DICT ? 1 : 0);
}
static MisplValue* builtin_impl_139(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_throw_builtin(argc, argv);
}
static MisplValue* builtin_impl_140(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_fail_builtin(argc, argv);
}
static MisplValue* builtin_impl_141(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_assert_builtin(argc, argv);
}
static MisplValue* builtin_impl_142(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_error_info(argc, argv);
}
static MisplValue* builtin_impl_143(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_error_field(argc, argv, "Message");
}
static MisplValue* builtin_impl_144(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_error_field(argc, argv, "Code");
}
static MisplValue* builtin_impl_145(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_error_field(argc, argv, "Type");
}
static MisplValue* builtin_impl_146(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_error_field(argc, argv, "Value");
}
static MisplValue* builtin_impl_147(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_has_error();
}
static MisplValue* builtin_impl_148(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return fn_clear_structured_error();
}

static MisplValue* builtin_is_null(int32_t argc, MisplValue** argv) {
    return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_NULL ? 1 : 0);
}
static MisplValue* builtin_decimal_scale(int32_t argc, MisplValue** argv) { return fn_decimal_field(argc, argv, 1); }
static MisplValue* builtin_decimal_abs(int32_t argc, MisplValue** argv) { return fn_decimal_field(argc, argv, 0); }
static MisplValue* builtin_decimal_string(int32_t argc, MisplValue** argv) { return fn_decimal_field(argc, argv, 2); }
static MisplValue* builtin_date(int32_t argc, MisplValue** argv) { return fn_date_ctor(argc, argv, 0); }
static MisplValue* builtin_datetime(int32_t argc, MisplValue** argv) { return fn_date_ctor(argc, argv, 1); }
static MisplValue* builtin_bytes_text(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 0); }
static MisplValue* builtin_bytes_len(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 1); }
static MisplValue* builtin_bytes_array(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 2); }
static MisplValue* builtin_bytes_copy(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 3); }
static MisplValue* builtin_bytes_base64(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 4); }
static MisplValue* builtin_bytes_hex(int32_t argc, MisplValue** argv) { return fn_bytes_convert(argc, argv, 5); }
static MisplValue* builtin_base64_decode(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    return fn_bytes_decode_text(val_to_cstr(argv[0]), 1);
}
static MisplValue* builtin_hex_decode(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv[0]) return mispl_unknown();
    return fn_bytes_decode_text(val_to_cstr(argv[0]), 0);
}
static MisplValue* builtin_is_decimal(int32_t argc, MisplValue** argv) {
    return mispl_bool(argc >= 1 && argv[0] && argv[0]->kind == MISPL_DECIMAL ? 1 : 0);
}
static MisplValue* builtin_is_date(int32_t argc, MisplValue** argv) {
    return mispl_bool(argc >= 1 && argv[0] && (argv[0]->kind == MISPL_DATE || argv[0]->kind == MISPL_DATETIME) ? 1 : 0);
}
/* ============================================================================
 * Native builtin hash dispatch (case-insensitive)
 * ============================================================================ */

typedef MisplValue* (*MisplBuiltinFn)(int32_t, MisplValue**);

typedef struct {
    const char* name;
    MisplBuiltinFn fn;
} MisplBuiltinEntry;

static MisplValue* fn_get_env(int32_t argc, MisplValue** argv);
static MisplValue* fn_set_env(int32_t argc, MisplValue** argv);
static MisplValue* fn_args(int32_t argc, MisplValue** argv);
static MisplValue* fn_exit(int32_t argc, MisplValue** argv);
static MisplValue* fn_sleep(int32_t argc, MisplValue** argv);
static MisplValue* fn_monotonic_ms(int32_t argc, MisplValue** argv);
static MisplValue* fn_sha256(int32_t argc, MisplValue** argv);
static MisplValue* fn_sha256_bytes(int32_t argc, MisplValue** argv);
static MisplValue* fn_hmac_sha256(int32_t argc, MisplValue** argv);
static MisplValue* fn_hmac_sha256_bytes(int32_t argc, MisplValue** argv);
static MisplValue* fn_random_bytes(int32_t argc, MisplValue** argv);
static MisplValue* fn_uuid_v4(int32_t argc, MisplValue** argv);
static MisplValue* fn_regex_match(int32_t argc, MisplValue** argv);
static MisplValue* fn_regex_find(int32_t argc, MisplValue** argv);
static MisplValue* fn_regex_find_all(int32_t argc, MisplValue** argv);
static MisplValue* fn_regex_replace(int32_t argc, MisplValue** argv);
static MisplValue* fn_regex_last_error(int32_t argc, MisplValue** argv);
static MisplValue* fn_load_module(int32_t argc, MisplValue** argv);
static MisplValue* fn_loaded_modules(int32_t argc, MisplValue** argv);
static MisplValue* fn_module_last_error(int32_t argc, MisplValue** argv);

static const MisplBuiltinEntry g_builtin_entries[] = {
    { "LOOKUP", builtin_impl_0 },
    { "ENTRY", builtin_impl_1 },
    { "NUMENTRIES", builtin_impl_2 },
    { "REMOVEENTRY", builtin_impl_3 },
    { "IFKNOWNSTRING", builtin_impl_4 },
    { "CHR", builtin_impl_5 },
    { "SUBSTR", builtin_impl_6 },
    { "INDEX", builtin_impl_7 },
    { "REPLACE", builtin_impl_8 },
    { "TRIM", builtin_impl_9 },
    { "UPPER", builtin_impl_10 },
    { "LOWER", builtin_impl_11 },
    { "LEN", builtin_impl_12 },
    { "TYPEOF", builtin_impl_13 },
    { "MESSAGE", builtin_impl_14 },
    { "PRINT", builtin_impl_15 },
    { "STRINGTOINTEGER", builtin_impl_16 },
    { "STRINGTOFRACTIONAL", builtin_impl_17 },
    { "INTEGERTOSTRING", builtin_impl_18 },
    { "TOSTRING", builtin_impl_18 },
    { "FRACTIONALTOSTRING", builtin_impl_19 },
    { "TODAY", builtin_impl_20 },
    { "NOW", builtin_impl_20 },
    { "DATETOSTRING", builtin_impl_21 },
    { "DATETIMETOSTRING", builtin_impl_21 },
    { "DATETIMETODATE", builtin_impl_22 },
    { "ENUMERATEDTOSTRING", builtin_impl_23 },
    { "CURRENTUSER", builtin_impl_24 },
    { "GETSITEATTRIBUTE", builtin_impl_25 },
    { "STRINGTODATE", builtin_impl_26 },
    { "ABS", builtin_impl_27 },
    { "SIGN", builtin_impl_28 },
    { "MIN", builtin_impl_29 },
    { "MAX", builtin_impl_30 },
    { "CLAMP", builtin_impl_31 },
    { "SQRT", builtin_impl_32 },
    { "CBRT", builtin_impl_33 },
    { "POW", builtin_impl_34 },
    { "EXP", builtin_impl_35 },
    { "LOG", builtin_impl_36 },
    { "LOG10", builtin_impl_37 },
    { "LOG2", builtin_impl_38 },
    { "SIN", builtin_impl_39 },
    { "COS", builtin_impl_40 },
    { "TAN", builtin_impl_41 },
    { "ASIN", builtin_impl_42 },
    { "ACOS", builtin_impl_43 },
    { "ATAN", builtin_impl_44 },
    { "SINH", builtin_impl_45 },
    { "COSH", builtin_impl_46 },
    { "TANH", builtin_impl_47 },
    { "ASINH", builtin_impl_48 },
    { "ACOSH", builtin_impl_49 },
    { "ATANH", builtin_impl_50 },
    { "ATAN2", builtin_impl_51 },
    { "HYPOT", builtin_impl_52 },
    { "DEGREES", builtin_impl_53 },
    { "RADIANS", builtin_impl_54 },
    { "FLOOR", builtin_impl_55 },
    { "CEIL", builtin_impl_56 },
    { "TRUNC", builtin_impl_57 },
    { "ROUND", builtin_impl_58 },
    { "FRAC", builtin_impl_59 },
    { "MOD", builtin_impl_60 },
    { "PI", builtin_impl_61 },
    { "E", builtin_impl_62 },
    { "FACTORIAL", builtin_impl_63 },
    { "GCD", builtin_impl_64 },
    { "LCM", builtin_impl_65 },
    { "ISFINITE", builtin_impl_66 },
    { "FILEOPEN", builtin_impl_67 },
    { "FILECLOSE", builtin_impl_68 },
    { "FILECLOSEALL", builtin_impl_69 },
    { "FILEREAD", builtin_impl_70 },
    { "FILEREADLINE", builtin_impl_71 },
    { "FILEEOF", builtin_impl_72 },
    { "FILEREADALL", builtin_impl_73 },
    { "FILEWRITE", builtin_impl_74 },
    { "FILEWRITELINE", builtin_impl_75 },
    { "FILEWRITEALL", builtin_impl_76 },
    { "FILEAPPENDALL", builtin_impl_77 },
    { "FILEEXISTS", builtin_impl_78 },
    { "FILEISFILE", builtin_impl_79 },
    { "FILEISDIRECTORY", builtin_impl_80 },
    { "FILESIZE", builtin_impl_81 },
    { "FILEDELETE", builtin_impl_82 },
    { "FILERENAME", builtin_impl_83 },
    { "FILECOPY", builtin_impl_84 },
    { "FILEMOVE", builtin_impl_85 },
    { "FILEMKDIR", builtin_impl_86 },
    { "FILEMKDIRS", builtin_impl_87 },
    { "FILERMDIR", builtin_impl_88 },
    { "FILELIST", builtin_impl_89 },
    { "FILESEEK", builtin_impl_90 },
    { "FILEREWIND", builtin_impl_91 },
    { "FILETELL", builtin_impl_92 },
    { "FILEFLUSH", builtin_impl_93 },
    { "FILEPATHJOIN", builtin_impl_94 },
    { "FILEPATHNAME", builtin_impl_95 },
    { "FILEPATHDIR", builtin_impl_96 },
    { "FILEPATHEXT", builtin_impl_97 },
    { "FILELASTERROR", builtin_impl_98 },
    { "LASTERROR", builtin_impl_98 },
    { "PADLEFT", builtin_impl_99 },
    { "PADRIGHT", builtin_impl_100 },
    { "CENTER", builtin_impl_101 },
    { "CENTERTEXT", builtin_impl_101 },
    { "CENTER_TEXT", builtin_impl_101 },
    { "WRAPTEXT", builtin_impl_102 },
    { "WRAP_TEXT", builtin_impl_102 },
    { "REPEAT", builtin_impl_103 },
    { "REPEATTEXT", builtin_impl_103 },
    { "RULE", builtin_impl_104 },
    { "BOX", builtin_impl_105 },
    { "FORMATNUMBER", builtin_impl_106 },
    { "NEWLINE", builtin_impl_107 },
    { "CLEARSCREEN", builtin_impl_108 },
    { "READLINE", builtin_impl_109 },
    { "ARRAY", builtin_impl_110 },
    { "ARRAYNEW", builtin_impl_110 },
    { "NEWARRAY", builtin_impl_110 },
    { "MAKEARRAY", builtin_impl_110 },
    { "ARRAYPUSH", builtin_impl_111 },
    { "ARRAYAPPEND", builtin_impl_111 },
    { "PUSH", builtin_impl_111 },
    { "ARRAYPOP", builtin_impl_112 },
    { "POP", builtin_impl_112 },
    { "ARRAYGET", builtin_impl_113 },
    { "ARRAYSET", builtin_impl_114 },
    { "ARRAYINSERT", builtin_impl_115 },
    { "ARRAYINSERTAT", builtin_impl_115 },
    { "ARRAYREMOVEAT", builtin_impl_116 },
    { "ARRAYREMOVE", builtin_impl_117 },
    { "ARRAYCLEAR", builtin_impl_118 },
    { "ARRAYCONTAINS", builtin_impl_119 },
    { "ARRAYINDEXOF", builtin_impl_120 },
    { "ARRAYSLICE", builtin_impl_121 },
    { "ARRAYREVERSE", builtin_impl_122 },
    { "ARRAYSORT", builtin_impl_123 },
    { "ARRAYCOPY", builtin_impl_124 },
    { "ARRAYJOIN", builtin_impl_125 },
    { "JOIN", builtin_impl_125 },
    { "ARRAYFROMTEXT", builtin_impl_126 },
    { "SPLIT", builtin_impl_126 },
    { "ARRAYLEN", builtin_impl_127 },
    { "ARRAYSIZE", builtin_impl_127 },
    { "ISARRAY", builtin_impl_128 },
    { "DICT", builtin_impl_129 },
    { "DICTNEW", builtin_impl_129 },
    { "NEWDICT", builtin_impl_129 },
    { "MAP", builtin_impl_129 },
    { "MAPNEW", builtin_impl_129 },
    { "DICTGET", builtin_impl_130 },
    { "MAPGET", builtin_impl_130 },
    { "DICTSET", builtin_impl_131 },
    { "MAPSET", builtin_impl_131 },
    { "DICTHAS", builtin_impl_132 },
    { "DICTCONTAINS", builtin_impl_132 },
    { "MAPHAS", builtin_impl_132 },
    { "DICTREMOVE", builtin_impl_133 },
    { "MAPREMOVE", builtin_impl_133 },
    { "DICTCLEAR", builtin_impl_134 },
    { "MAPCLEAR", builtin_impl_134 },
    { "DICTKEYS", builtin_impl_135 },
    { "MAPKEYS", builtin_impl_135 },
    { "DICTVALUES", builtin_impl_136 },
    { "MAPVALUES", builtin_impl_136 },
    { "DICTLEN", builtin_impl_137 },
    { "DICTSIZE", builtin_impl_137 },
    { "MAPSIZE", builtin_impl_137 },
    { "ISDICT", builtin_impl_138 },
    { "ISMAP", builtin_impl_138 },
    { "THROW", builtin_impl_139 },
    { "THROWERROR", builtin_impl_139 },
    { "RAISE", builtin_impl_139 },
    { "ERROR", builtin_impl_140 },
    { "FAIL", builtin_impl_140 },
    { "ASSERT", builtin_impl_141 },
    { "ERRORINFO", builtin_impl_142 },
    { "ERRORMESSAGE", builtin_impl_143 },
    { "ERRORCODE", builtin_impl_144 },
    { "ERRORTYPE", builtin_impl_145 },
    { "ERRORVALUE", builtin_impl_146 },
    { "HASERROR", builtin_impl_147 },
    { "CLEARERROR", builtin_impl_148 },
    { "ISNULL", builtin_is_null },
    { "JSONPARSE", fn_json_parse },
    { "JSONSTRINGIFY", fn_json_stringify },
    { "DECIMAL", fn_decimal_ctor },
    { "DECIMALROUND", fn_decimal_round },
    { "DECIMALABS", builtin_decimal_abs },
    { "DECIMALSCALE", builtin_decimal_scale },
    { "DECIMALSTRING", builtin_decimal_string },
    { "DECIMALTOSTRING", builtin_decimal_string },
    { "DATE", builtin_date },
    { "DATETIME", builtin_datetime },
    { "DATEADD", fn_date_add },
    { "DATEDIFF", fn_date_diff },
    { "DATEPART", fn_date_part },
    { "BYTES", fn_bytes_ctor },
    { "BINARY", fn_bytes_ctor },
    { "BYTESOF", fn_bytes_ctor },
    { "BYTESTEXT", builtin_bytes_text },
    { "BYTESTOSTRING", builtin_bytes_text },
    { "BYTESLEN", builtin_bytes_len },
    { "BYTELEN", builtin_bytes_len },
    { "BYTELENGTH", builtin_bytes_len },
    { "BYTESTOARRAY", builtin_bytes_array },
    { "BYTESCOPY", builtin_bytes_copy },
    { "BYTESBASE64", builtin_bytes_base64 },
    { "BASE64ENCODE", builtin_bytes_base64 },
    { "BYTESHEX", builtin_bytes_hex },
    { "HEXENCODE", builtin_bytes_hex },
    { "BASE64DECODE", builtin_base64_decode },
    { "BYTESFROMBASE64", builtin_base64_decode },
    { "HEXDECODE", builtin_hex_decode },
    { "BYTESFROMHEX", builtin_hex_decode },
    { "BYTESGET", fn_bytes_get },
    { "BYTESSLICE", fn_bytes_slice },
    { "BYTESCONCAT", fn_bytes_concat },
    { "ARRAYMAP", fn_array_map },
    { "ARRAYFILTER", fn_array_filter },
    { "ARRAYREDUCE", fn_array_reduce },
    { "APPLY", fn_apply },
    { "CALL", fn_apply },
    { "GC", fn_gc },
    { "MEMORYSTATS", fn_memory_stats },
    { "ISDECIMAL", builtin_is_decimal },
    { "ISDATE", builtin_is_date },
    /* OS, processus et horloge */
    { "GETENV", fn_get_env },
    { "SETENV", fn_set_env },
    { "ARGS", fn_args },
    { "EXIT", fn_exit },
    { "SLEEP", fn_sleep },
    { "MONOTONICMS", fn_monotonic_ms },
    /* Cryptographie, aléatoire et identifiants */
    { "SHA256", fn_sha256 },
    { "SHA256BYTES", fn_sha256_bytes },
    { "HMACSHA256", fn_hmac_sha256 },
    { "HMACSHA256BYTES", fn_hmac_sha256_bytes },
    { "RANDOMBYTES", fn_random_bytes },
    { "UUID", fn_uuid_v4 },
    { "UUIDV4", fn_uuid_v4 },
    /* Expressions régulières */
    { "REGEXMATCH", fn_regex_match },
    { "REGEXFIND", fn_regex_find },
    { "REGEXFINDALL", fn_regex_find_all },
    { "REGEXREPLACE", fn_regex_replace },
    { "REGEXLASTERROR", fn_regex_last_error },
    /* Modules natifs dynamiques */
    { "LOADMODULE", fn_load_module },
    { "LOADEDMODULES", fn_loaded_modules },
    { "MODULELASTERROR", fn_module_last_error },
};

#define MISPL_BUILTIN_ENTRY_COUNT (sizeof(g_builtin_entries) / sizeof(g_builtin_entries[0]))
#define MISPL_BUILTIN_BUCKET_CAP 1024

static size_t builtin_hash_ci(const char* s) {
    uint64_t h = 1469598103934665603ULL;
    const unsigned char* p = (const unsigned char*)(s ? s : "");
    while (*p) {
        h ^= (uint64_t)tolower(*p++);
        h *= 1099511628211ULL;
    }
    return (size_t)h;
}

static _Thread_local int g_builtin_buckets[MISPL_BUILTIN_BUCKET_CAP];
static _Thread_local int g_builtin_ready = 0;

static void builtin_hash_init(void) {
    if (g_builtin_ready) return;
    memset(g_builtin_buckets, 0, sizeof(g_builtin_buckets));
    for (size_t i = 0; i < MISPL_BUILTIN_ENTRY_COUNT; i++) {
        size_t mask = MISPL_BUILTIN_BUCKET_CAP - 1;
        size_t slot = builtin_hash_ci(g_builtin_entries[i].name) & mask;
        while (g_builtin_buckets[slot] != 0) slot = (slot + 1) & mask;
        g_builtin_buckets[slot] = (int)i + 1;
    }
    g_builtin_ready = 1;
}

static MisplBuiltinFn builtin_lookup(const char* name) {
    if (!name) return NULL;
    builtin_hash_init();
    size_t mask = MISPL_BUILTIN_BUCKET_CAP - 1;
    size_t slot = builtin_hash_ci(name) & mask;
    for (;;) {
        int v = g_builtin_buckets[slot];
        if (v == 0) return NULL;
        const MisplBuiltinEntry* e = &g_builtin_entries[v - 1];
        if (mispl_stricmp(e->name, name) == 0) return e->fn;
        slot = (slot + 1) & mask;
    }
}

MisplValue* mispl_call_builtin(const char* name, int32_t argc, MisplValue** argv) {
    if (!name) return mispl_unknown();
    MisplBuiltinFn fn = builtin_lookup(name);
    if (!fn) fn = (MisplBuiltinFn)mispl_native_lookup(name);
    if (fn) return fn(argc, argv);

    /* Fallback: allow overriding any external function via --ctx funcName=val */
    MisplValue* override = mispl_ctx_get(name);
    if (override) return override;
    return mispl_unknown();
}

MisplValue* mispl_call_value_or_builtin(MisplValue* callable, const char* name,
                                        int32_t argc, MisplValue** argv) {
    if (callable && callable->kind == MISPL_FUNCTION) {
        return mispl_call_value(callable, argc, argv);
    }
    return mispl_call_builtin(name, argc, argv);
}

/* ============================================================================
 * Backend OS, cryptographie autonome, regex et chargement dynamique de modules
 * ============================================================================ */

static int g_cli_argc = 0;
static char** g_cli_argv = NULL;

static void mispl_cli_args_free(void) {
    if (g_cli_argv) {
        for (int i = 0; i < g_cli_argc; i++) {
            free(g_cli_argv[i]);
        }
        free(g_cli_argv);
        g_cli_argv = NULL;
    }
    g_cli_argc = 0;
}

static void mispl_cli_args_push(const char* value) {
    if (!value) value = "";
    char** grown = (char**)realloc(g_cli_argv, (size_t)(g_cli_argc + 1) * sizeof(char*));
    if (!grown) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    size_t len = strlen(value);
    char* copy = (char*)malloc(len + 1);
    if (!copy) {
        fprintf(stderr, "MISPL runtime: out of memory\n");
        exit(1);
    }
    memcpy(copy, value, len + 1);
    g_cli_argv = grown;
    g_cli_argv[g_cli_argc++] = copy;
}

static MisplValue* fn_get_env(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv || !argv[0]) return mispl_unknown();
    const char* name = val_to_cstr(argv[0]);
    if (!name || name[0] == '\0') {
        return (argc >= 2 && argv[1]) ? argv[1] : mispl_unknown();
    }
    const char* val = getenv(name);
    if (!val) {
        return (argc >= 2 && argv[1]) ? argv[1] : mispl_unknown();
    }
    return mispl_str(val);
}

static MisplValue* fn_set_env(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv || !argv[0]) return mispl_bool(0);
    const char* name = val_to_cstr(argv[0]);
    const char* value = argv[1] ? val_to_cstr(argv[1]) : "";
    if (!name || name[0] == '\0' || strchr(name, '=') != NULL) {
        return mispl_bool(0);
    }
#ifdef _WIN32
    return mispl_bool(_putenv_s(name, value ? value : "") == 0 ? 1 : 0);
#else
    return mispl_bool(setenv(name, value ? value : "", 1) == 0 ? 1 : 0);
#endif
}

static MisplValue* fn_args(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    MisplValue* arr = make_empty_array();
    MisplArray* a = as_array(arr);
    for (int i = 0; i < g_cli_argc; i++) {
        array_push_raw(a, mispl_str(g_cli_argv[i]));
    }
    return arr;
}

static MisplValue* fn_exit(int32_t argc, MisplValue** argv) {
    int64_t code = 0;
    if (argc >= 1 && argv && argv[0] && argv[0]->kind != MISPL_UNKNOWN) {
        if (!val_to_int(argv[0], &code)) code = 1;
    }
    mispl_cli_args_free();
    mispl_runtime_cleanup();
    exit((int)code);
    return mispl_unknown();
}

static MisplValue* fn_sleep(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv || !argv[0]) return mispl_bool(0);
    double ms = 0.0;
    if (!val_to_double(argv[0], &ms) || ms < 0.0 || !isfinite(ms)) {
        return mispl_bool(0);
    }
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec req;
    req.tv_sec = (time_t)(ms / 1000.0);
    double rem_ms = ms - ((double)req.tv_sec * 1000.0);
    if (rem_ms < 0.0) rem_ms = 0.0;
    req.tv_nsec = (long)(rem_ms * 1000000.0);
    if (req.tv_nsec >= 1000000000L) {
        req.tv_sec += 1;
        req.tv_nsec -= 1000000000L;
    }
    struct timespec rem;
    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
#endif
    return mispl_bool(1);
}

static MisplValue* fn_monotonic_ms(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
#ifdef _WIN32
    return mispl_int((int64_t)GetTickCount64());
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return mispl_int(0);
    }
    int64_t ms = (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
    return mispl_int(ms);
#endif
}

/* ---- SHA-256 (FIPS 180-4) & HMAC-SHA-256 (RFC 2104) autonome ------------ */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} MisplSha256Ctx;

static uint32_t sha256_rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

static const uint32_t MISPL_SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static void sha256_transform(MisplSha256Ctx* ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0; i < 16; i++) {
        m[i] = ((uint32_t)data[i * 4] << 24)
             | ((uint32_t)data[i * 4 + 1] << 16)
             | ((uint32_t)data[i * 4 + 2] << 8)
             | ((uint32_t)data[i * 4 + 3]);
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = sha256_rotr(m[i - 15], 7) ^ sha256_rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = sha256_rotr(m[i - 2], 17) ^ sha256_rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = sha256_rotr(e, 6) ^ sha256_rotr(e, 11) ^ sha256_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + s1 + ch + MISPL_SHA256_K[i] + m[i];
        uint32_t s0 = sha256_rotr(a, 2) ^ sha256_rotr(a, 13) ^ sha256_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = s0 + maj;

        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(MisplSha256Ctx* ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(MisplSha256Ctx* ctx, const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(MisplSha256Ctx* ctx, uint8_t hash[32]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }

    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int k = 0; k < 8; k++) {
        ctx->data[63 - k] = (uint8_t)((ctx->bitlen >> (k * 8)) & 0xFFu);
    }
    sha256_transform(ctx, ctx->data);

    for (int k = 0; k < 8; k++) {
        hash[k * 4]     = (uint8_t)((ctx->state[k] >> 24) & 0xFFu);
        hash[k * 4 + 1] = (uint8_t)((ctx->state[k] >> 16) & 0xFFu);
        hash[k * 4 + 2] = (uint8_t)((ctx->state[k] >> 8) & 0xFFu);
        hash[k * 4 + 3] = (uint8_t)(ctx->state[k] & 0xFFu);
    }
}

static void sha256_compute(const uint8_t* data, size_t len, uint8_t out[32]) {
    MisplSha256Ctx ctx;
    sha256_init(&ctx);
    if (data && len > 0) sha256_update(&ctx, data, len);
    sha256_final(&ctx, out);
}

static void hmac_sha256_compute(const uint8_t* key, size_t key_len,
                                const uint8_t* data, size_t data_len,
                                uint8_t out[32]) {
    uint8_t k_block[64];
    memset(k_block, 0, sizeof(k_block));
    if (key_len > 64) {
        sha256_compute(key, key_len, k_block);
    } else if (key && key_len > 0) {
        memcpy(k_block, key, key_len);
    }

    uint8_t ipad[64], opad[64];
    for (int i = 0; i < 64; i++) {
        ipad[i] = (uint8_t)(k_block[i] ^ 0x36u);
        opad[i] = (uint8_t)(k_block[i] ^ 0x5cu);
    }

    uint8_t inner[32];
    MisplSha256Ctx ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, ipad, 64);
    if (data && data_len > 0) sha256_update(&ctx, data, data_len);
    sha256_final(&ctx, inner);

    sha256_init(&ctx);
    sha256_update(&ctx, opad, 64);
    sha256_update(&ctx, inner, 32);
    sha256_final(&ctx, out);
}

static int crypto_value_bytes(MisplValue* v, const uint8_t** data, size_t* len) {
    if (!v) return 0;
    if (v->kind == MISPL_BINARY) {
        MisplBytes* b = (MisplBytes*)v->v.p;
        *data = b ? (const uint8_t*)b->data : (const uint8_t*)"";
        *len = b ? b->len : 0;
        return 1;
    }
    const char* s = val_to_cstr(v);
    *data = (const uint8_t*)(s ? s : "");
    *len = s ? strlen(s) : 0;
    return 1;
}

static MisplValue* bytes_to_hex_value(const uint8_t* bytes, size_t len) {
    static const char HEX[] = "0123456789abcdef";
    char* hex = (char*)mispl_malloc(len * 2 + 1);
    for (size_t i = 0; i < len; i++) {
        hex[i * 2]     = HEX[(bytes[i] >> 4) & 0x0Fu];
        hex[i * 2 + 1] = HEX[bytes[i] & 0x0Fu];
    }
    hex[len * 2] = '\0';
    MisplValue* r = alloc_value();
    r->kind = MISPL_STRING;
    r->v.s = hex;
    return r;
}

static MisplValue* fn_sha256(int32_t argc, MisplValue** argv) {
    const uint8_t* data = (const uint8_t*)"";
    size_t len = 0;
    if (argc >= 1 && argv && argv[0]) crypto_value_bytes(argv[0], &data, &len);
    uint8_t digest[32];
    sha256_compute(data, len, digest);
    return bytes_to_hex_value(digest, 32);
}

static MisplValue* fn_sha256_bytes(int32_t argc, MisplValue** argv) {
    const uint8_t* data = (const uint8_t*)"";
    size_t len = 0;
    if (argc >= 1 && argv && argv[0]) crypto_value_bytes(argv[0], &data, &len);
    uint8_t digest[32];
    sha256_compute(data, len, digest);
    return make_bytes(digest, 32);
}

static MisplValue* fn_hmac_sha256(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv) return mispl_unknown();
    const uint8_t* key = (const uint8_t*)"";
    const uint8_t* data = (const uint8_t*)"";
    size_t key_len = 0, data_len = 0;
    crypto_value_bytes(argv[0], &key, &key_len);
    crypto_value_bytes(argv[1], &data, &data_len);
    uint8_t mac[32];
    hmac_sha256_compute(key, key_len, data, data_len, mac);
    return bytes_to_hex_value(mac, 32);
}

static MisplValue* fn_hmac_sha256_bytes(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv) return mispl_unknown();
    const uint8_t* key = (const uint8_t*)"";
    const uint8_t* data = (const uint8_t*)"";
    size_t key_len = 0, data_len = 0;
    crypto_value_bytes(argv[0], &key, &key_len);
    crypto_value_bytes(argv[1], &data, &data_len);
    uint8_t mac[32];
    hmac_sha256_compute(key, key_len, data, data_len, mac);
    return make_bytes(mac, 32);
}

static int mispl_fill_random_bytes(uint8_t* buf, size_t count) {
    if (count == 0) return 1;
#ifdef _WIN32
    return BCryptGenRandom(NULL, buf, (ULONG)count, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 1 : 0;
#else
    FILE* f = fopen("/dev/urandom", "rb");
    if (!f) return 0;
    size_t total = 0;
    while (total < count) {
        size_t n = fread(buf + total, 1, count - total, f);
        if (n == 0) {
            fclose(f);
            return 0;
        }
        total += n;
    }
    fclose(f);
    return 1;
#endif
}

static MisplValue* fn_random_bytes(int32_t argc, MisplValue** argv) {
    if (argc < 1 || !argv || !argv[0]) return mispl_unknown();
    int64_t count = 0;
    if (!val_to_int(argv[0], &count) || count < 0 || count > 1024 * 1024) {
        return mispl_unknown();
    }
    if (count == 0) return make_bytes("", 0);
    uint8_t* buf = (uint8_t*)malloc((size_t)count);
    if (!buf) return mispl_unknown();
    if (!mispl_fill_random_bytes(buf, (size_t)count)) {
        free(buf);
        return mispl_unknown();
    }
    MisplValue* result = make_bytes(buf, (size_t)count);
    free(buf);
    return result;
}

static MisplValue* fn_uuid_v4(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    uint8_t b[16];
    if (!mispl_fill_random_bytes(b, sizeof(b))) return mispl_unknown();
    b[6] = (uint8_t)((b[6] & 0x0Fu) | 0x40u); /* version 4 */
    b[8] = (uint8_t)((b[8] & 0x3Fu) | 0x80u); /* variant RFC 4122 */
    char buf[40];
    snprintf(buf, sizeof(buf),
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return mispl_str(buf);
}

/* ---- Expressions régulières (POSIX REG_EXTENDED sous Unix) -------------- */

static _Thread_local char g_regex_last_error[256] = "";

static void regex_clear_error(void) {
    g_regex_last_error[0] = '\0';
}

static void regex_set_error(const char* msg) {
    snprintf(g_regex_last_error, sizeof(g_regex_last_error), "%s", msg ? msg : "erreur regex");
}

static MisplValue* fn_regex_last_error(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    return mispl_str(g_regex_last_error);
}

#ifndef _WIN32
static int regex_compile_flags(regex_t* rx, const char* pattern, const char* flags) {
    int cflags = REG_EXTENDED;
    if (flags) {
        for (const char* p = flags; *p; p++) {
            if (*p == 'i' || *p == 'I') cflags |= REG_ICASE;
            else if (*p == 'n' || *p == 'N' || *p == 'm' || *p == 'M') cflags |= REG_NEWLINE;
        }
    }
    int rc = regcomp(rx, pattern ? pattern : "", cflags);
    if (rc != 0) {
        regerror(rc, rx, g_regex_last_error, sizeof(g_regex_last_error));
        return 0;
    }
    regex_clear_error();
    return 1;
}

static int regex_flag_first_only(const char* flags) {
    if (!flags) return 0;
    for (const char* p = flags; *p; p++) {
        if (*p == '1' || *p == 'f' || *p == 'F') return 1;
    }
    return 0;
}

static MisplValue* fn_regex_match(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv) return mispl_bool(0);
    const char* text = argv[0] ? val_to_cstr(argv[0]) : "";
    const char* pattern = argv[1] ? val_to_cstr(argv[1]) : "";
    const char* flags = (argc >= 3 && argv[2]) ? val_to_cstr(argv[2]) : "";
    regex_t rx;
    if (!regex_compile_flags(&rx, pattern, flags)) return mispl_bool(0);
    int rc = regexec(&rx, text, 0, NULL, 0);
    regfree(&rx);
    return mispl_bool(rc == 0 ? 1 : 0);
}

static MisplValue* fn_regex_find(int32_t argc, MisplValue** argv) {
    if (argc < 2 || !argv) return mispl_unknown();
    const char* text = argv[0] ? val_to_cstr(argv[0]) : "";
    const char* pattern = argv[1] ? val_to_cstr(argv[1]) : "";
    const char* flags = (argc >= 3 && argv[2]) ? val_to_cstr(argv[2]) : "";
    regex_t rx;
    if (!regex_compile_flags(&rx, pattern, flags)) return mispl_unknown();

    size_t nmatch = rx.re_nsub + 1;
    if (nmatch > 32) nmatch = 32;
    regmatch_t matches[32];
    int rc = regexec(&rx, text, nmatch, matches, 0);
    if (rc != 0) {
        regfree(&rx);
        return mispl_unknown();
    }

    MisplValue* dict = make_empty_dict();
    MisplDict* d = as_dict(dict);
    regoff_t start = matches[0].rm_so;
    regoff_t end = matches[0].rm_eo;
    size_t mlen = (end >= start && start >= 0) ? (size_t)(end - start) : 0;
    MisplValue* full = alloc_value();
    full->kind = MISPL_STRING;
    full->v.s = mispl_strndup(text + start, mlen);
    dict_set_raw(d, "Match", full);
    dict_set_raw(d, "Start", mispl_int((int64_t)start));
    dict_set_raw(d, "End", mispl_int((int64_t)end));

    MisplValue* groups = make_empty_array();
    MisplArray* ga = as_array(groups);
    for (size_t i = 1; i < nmatch; i++) {
        if (matches[i].rm_so < 0 || matches[i].rm_eo < matches[i].rm_so) {
            array_push_raw(ga, mispl_unknown());
        } else {
            size_t gl = (size_t)(matches[i].rm_eo - matches[i].rm_so);
            MisplValue* g = alloc_value();
            g->kind = MISPL_STRING;
            g->v.s = mispl_strndup(text + matches[i].rm_so, gl);
            array_push_raw(ga, g);
        }
    }
    dict_set_raw(d, "Groups", groups);
    regfree(&rx);
    return dict;
}

static MisplValue* fn_regex_find_all(int32_t argc, MisplValue** argv) {
    MisplValue* arr = make_empty_array();
    if (argc < 2 || !argv) return arr;
    const char* text = argv[0] ? val_to_cstr(argv[0]) : "";
    const char* pattern = argv[1] ? val_to_cstr(argv[1]) : "";
    const char* flags = (argc >= 3 && argv[2]) ? val_to_cstr(argv[2]) : "";
    regex_t rx;
    if (!regex_compile_flags(&rx, pattern, flags)) return arr;

    MisplArray* out = as_array(arr);
    const char* cursor = text;
    size_t text_len = strlen(text);
    const char* text_end = text + text_len;
    regmatch_t m;
    int eflags = 0;

    while (cursor <= text_end) {
        if (regexec(&rx, cursor, 1, &m, eflags) != 0) break;
        if (m.rm_so < 0 || m.rm_eo < m.rm_so) break;
        size_t mlen = (size_t)(m.rm_eo - m.rm_so);
        MisplValue* item = alloc_value();
        item->kind = MISPL_STRING;
        item->v.s = mispl_strndup(cursor + m.rm_so, mlen);
        array_push_raw(out, item);

        if (mlen == 0) {
            if (cursor >= text_end) break;
            cursor += (size_t)m.rm_eo + 1;
        } else {
            cursor += (size_t)m.rm_eo;
        }
        eflags = REG_NOTBOL;
    }

    regfree(&rx);
    return arr;
}

static void regex_append_replacement(MisplBuf* out, const char* replacement,
                                     const char* base, const regmatch_t* matches,
                                     size_t nmatch) {
    for (const char* p = replacement; *p; p++) {
        if (*p == '$' && p[1] != '\0') {
            if (p[1] == '$') {
                mbuf_putc(out, '$');
                p++;
                continue;
            }
            if (p[1] >= '0' && p[1] <= '9') {
                size_t idx = (size_t)(p[1] - '0');
                p++;
                if (idx < nmatch && matches[idx].rm_so >= 0 && matches[idx].rm_eo >= matches[idx].rm_so) {
                    mbuf_append_n(out, base + matches[idx].rm_so,
                                  (size_t)(matches[idx].rm_eo - matches[idx].rm_so));
                }
                continue;
            }
        }
        mbuf_putc(out, *p);
    }
}

static MisplValue* fn_regex_replace(int32_t argc, MisplValue** argv) {
    if (argc < 3 || !argv) return mispl_unknown();
    const char* text = argv[0] ? val_to_cstr(argv[0]) : "";
    const char* pattern = argv[1] ? val_to_cstr(argv[1]) : "";
    const char* replacement = argv[2] ? val_to_cstr(argv[2]) : "";
    const char* flags = (argc >= 4 && argv[3]) ? val_to_cstr(argv[3]) : "";
    regex_t rx;
    if (!regex_compile_flags(&rx, pattern, flags)) return mispl_unknown();

    int first_only = regex_flag_first_only(flags);
    size_t nmatch = rx.re_nsub + 1;
    if (nmatch > 10) nmatch = 10;
    regmatch_t matches[10];

    MisplBuf out;
    mbuf_init(&out);
    const char* cursor = text;
    const char* text_end = text + strlen(text);
    int eflags = 0;

    while (cursor <= text_end) {
        if (regexec(&rx, cursor, nmatch, matches, eflags) != 0) {
            mbuf_append(&out, cursor);
            break;
        }
        if (matches[0].rm_so < 0 || matches[0].rm_eo < matches[0].rm_so) {
            mbuf_append(&out, cursor);
            break;
        }
        mbuf_append_n(&out, cursor, (size_t)matches[0].rm_so);
        regex_append_replacement(&out, replacement, cursor, matches, nmatch);

        size_t mlen = (size_t)(matches[0].rm_eo - matches[0].rm_so);
        if (first_only) {
            mbuf_append(&out, cursor + matches[0].rm_eo);
            break;
        }
        if (mlen == 0) {
            if (cursor + matches[0].rm_eo >= text_end) break;
            mbuf_putc(&out, cursor[matches[0].rm_eo]);
            cursor += (size_t)matches[0].rm_eo + 1;
        } else {
            cursor += (size_t)matches[0].rm_eo;
        }
        eflags = REG_NOTBOL;
    }

    regfree(&rx);
    return mbuf_to_value(&out);
}
#else
static MisplValue* regex_unsupported_value(void) {
    regex_set_error("expressions regulieres POSIX non disponibles sur cette cible Windows");
    return mispl_unknown();
}
static MisplValue* fn_regex_match(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    regex_set_error("expressions regulieres POSIX non disponibles sur cette cible Windows");
    return mispl_bool(0);
}
static MisplValue* fn_regex_find(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return regex_unsupported_value();
}
static MisplValue* fn_regex_find_all(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    regex_set_error("expressions regulieres POSIX non disponibles sur cette cible Windows");
    return make_empty_array();
}
static MisplValue* fn_regex_replace(int32_t argc, MisplValue** argv) {
    (void)argc; (void)argv;
    return regex_unsupported_value();
}
#endif

/* ---- Chargement dynamique de modules natifs (dlopen / LoadLibrary) ------ */

#define MISPL_MAX_LOADED_MODULES 64

typedef struct {
    char path[512];
    void* handle;
    int abi_version;
} MisplLoadedModule;

static MisplLoadedModule g_loaded_modules[MISPL_MAX_LOADED_MODULES];
static int g_loaded_module_count = 0;
static _Thread_local char g_module_last_error[512] = "";

static void module_set_error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_module_last_error, sizeof(g_module_last_error), fmt, args);
    va_end(args);
}

static MisplValue* module_info_dict(const MisplLoadedModule* m) {
    MisplValue* info = make_empty_dict();
    MisplDict* d = as_dict(info);
    dict_set_raw(d, "Path", mispl_str(m->path));
    dict_set_raw(d, "AbiVersion", mispl_int((int64_t)m->abi_version));
    dict_set_raw(d, "Loaded", mispl_bool(1));
    return info;
}

static MisplValue* fn_load_module(int32_t argc, MisplValue** argv) {
    g_module_last_error[0] = '\0';
    if (argc < 1 || !argv || !argv[0]) {
        module_set_error("LoadModule(chemin) requiert un chemin de bibliotheque");
        return mispl_unknown();
    }
    const char* path = val_to_cstr(argv[0]);
    if (!path || path[0] == '\0') {
        module_set_error("LoadModule: chemin vide");
        return mispl_unknown();
    }

    for (int i = 0; i < g_loaded_module_count; i++) {
        if (strcmp(g_loaded_modules[i].path, path) == 0) {
            return module_info_dict(&g_loaded_modules[i]);
        }
    }
    if (g_loaded_module_count >= MISPL_MAX_LOADED_MODULES) {
        module_set_error("nombre maximal de modules dynamiques atteint (%d)", MISPL_MAX_LOADED_MODULES);
        return mispl_unknown();
    }

#ifdef _WIN32
    HMODULE handle = LoadLibraryA(path);
    if (!handle) {
        module_set_error("LoadLibrary('%s') a echoue (code Windows %lu)", path, (unsigned long)GetLastError());
        return mispl_unknown();
    }
    MisplNativeFn init_fn = (MisplNativeFn)(void*)GetProcAddress(handle, "mispl_module_init");
    if (!init_fn) {
        module_set_error("symbole 'mispl_module_init' introuvable dans '%s'", path);
        FreeLibrary(handle);
        return mispl_unknown();
    }
#else
    dlerror();
    void* handle = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    if (!handle) {
        const char* err = dlerror();
        module_set_error("dlopen('%s') a echoue : %s", path, err ? err : "erreur inconnue");
        return mispl_unknown();
    }
    dlerror();
    void* sym = dlsym(handle, "mispl_module_init");
    const char* sym_err = dlerror();
    if (!sym || sym_err) {
        module_set_error("symbole 'mispl_module_init' introuvable dans '%s' : %s",
                         path, sym_err ? sym_err : "absent");
        dlclose(handle);
        return mispl_unknown();
    }
    MisplNativeFn init_fn = (MisplNativeFn)sym;
#endif

    MisplValue* abi_val = init_fn(0, NULL);
    int64_t abi_ver = 0;
    if (!abi_val || !val_to_int(abi_val, &abi_ver)) {
        module_set_error("mispl_module_init('%s') n'a pas retourne de version ABI entiere", path);
        return mispl_unknown();
    }
    if ((int)abi_ver != MISPL_SDK_ABI_VERSION) {
        module_set_error("version ABI incompatible pour '%s' : recu %lld, attendu %d",
                         path, (long long)abi_ver, MISPL_SDK_ABI_VERSION);
        return mispl_unknown();
    }

    MisplLoadedModule* slot = &g_loaded_modules[g_loaded_module_count++];
    snprintf(slot->path, sizeof(slot->path), "%s", path);
    slot->handle = (void*)handle;
    slot->abi_version = (int)abi_ver;
    return module_info_dict(slot);
}

static MisplValue* fn_loaded_modules(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    MisplValue* arr = make_empty_array();
    MisplArray* a = as_array(arr);
    for (int i = 0; i < g_loaded_module_count; i++) {
        array_push_raw(a, mispl_str(g_loaded_modules[i].path));
    }
    return arr;
}

static MisplValue* fn_module_last_error(int32_t argc, MisplValue** argv) {
    (void)argc;
    (void)argv;
    return mispl_str(g_module_last_error);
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
    char stack_marker = 0;
    mispl_runtime_thread_init(&stack_marker);
    int after_dash = 0;
    for (int i = 1; i < argc; i++) {
        if (!after_dash && strcmp(argv[i], "--") == 0) {
            after_dash = 1;
            continue;
        }
        if (!after_dash && strcmp(argv[i], "--ctx") == 0 && i + 1 < argc) {
            const char* kv = argv[++i];
            const char* eq = strchr(kv, '=');
            if (eq) {
                char* key = mispl_strndup(kv, (size_t)(eq - kv));
                mispl_ctx_set(key, parse_ctx_value(eq + 1));
            }
            continue;
        }
        mispl_cli_args_push(argv[i]);
    }

    MisplValue* result = mispl_main();
    if (mispl_error_active()) mispl_fatal_error();
    print_value(result);
    mispl_cli_args_free();
    mispl_runtime_cleanup();
    return 0;
}
