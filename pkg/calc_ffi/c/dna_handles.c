/* Audited C11 handle/arena/UTF-16 bridge for `dnacalc_functions.h` and `dnacalc_formulas.h`.
 * Pure C owns only opaque handles, thread-owner IDs, `dna_table` allocations, and `dna_function`
 * callback frames. All formula parsing, Excel functions, dynamic arrays, Explorer steps,
 * completions, call tips, syntax highlighting, and number formatting execute in pure Blood.
 */
#include "dnacalc_formulas.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
static uint64_t bc_current_thread_id(void) { return (uint64_t)GetCurrentThreadId(); }
#else
#include <pthread.h>
static uint64_t bc_current_thread_id(void) { return (uint64_t)(uintptr_t)pthread_self(); }
#endif

/* Pure-Blood entrypoints exported from `pkg/calc_ffi/abi.blood`.
 * Results use a compact tagged wire buffer (UTF-8 strings + IEEE doubles + shapes)
 * allocated via C callbacks `bc_abi_table_*`, eliminating struct-union ABI hazards.
 */
extern int32_t bc_ffi_eval_call(
    uint64_t date_1904, double now_serial, uint64_t seed, uint32_t processor,
    const uint8_t *fn_utf8, size_t fn_len,
    const uint8_t *args_wire, size_t args_len,
    uint8_t *out_wire, size_t out_cap, size_t *out_len);

extern int32_t bc_ffi_eval_formula(
    uint64_t date_1904, double now_serial, uint64_t seed, uint32_t processor,
    uint32_t mode, /* 0=value, 1=shown, 2=problems, 3=steps, 4=part, 5=reads */
    const uint8_t *formula_utf8, size_t formula_len,
    const uint8_t *place_utf8, size_t place_len,
    const uint8_t *cells_wire, size_t cells_len,
    const uint8_t *names_wire, size_t names_len,
    const uint8_t *extra_utf8, size_t extra_len,
    uint32_t span_start, uint32_t span_len,
    uint8_t *out_wire, size_t out_cap, size_t *out_len);

extern int32_t bc_ffi_editor_op(
    uint32_t op, /* 0=functions, 1=complete, 2=call_at, 3=highlight, 4=parameters */
    const uint8_t *text_utf8, size_t text_len,
    uint32_t caret,
    uint8_t *out_wire, size_t out_cap, size_t *out_len);

uint64_t bc_abi_thread_id(void) { return bc_current_thread_id(); }
void DNA_API bc_c_dna_free(const dna_table *answer);
size_t DNA_API bc_c_dna_length(const dna_char *text);

/* ---- Wire encoding helpers ----
 * Value encoding:
 *   u8 tag: 0=EMPTY, 1=NUMBER(f64 LE), 2=TEXT(u32 len + utf8), 3=BOOL(u8),
 *           4=ERROR(i32 LE Excel code), 5=ARRAY(u32 rows, u32 cols, cells...),
 *           6=MISSING, 7=NOT_MODELED(u32 len + utf8)
 * Table encoding:
 *   u32 rows, u32 cols, followed by rows*cols encoded values.
 */
#define BC_WIRE_INIT_CAP 4096u
#define BC_MAX_CELLS 4194304ull

typedef struct bc_buf {
    uint8_t *data;
    size_t len;
    size_t cap;
    int oom;
} bc_buf;

static void bc_buf_init(bc_buf *b) {
    b->data = NULL; b->len = 0; b->cap = 0; b->oom = 0;
}
static void bc_buf_free(bc_buf *b) {
    free(b->data); b->data = NULL; b->len = 0; b->cap = 0;
}
static int bc_buf_reserve(bc_buf *b, size_t extra) {
    if (b->oom) return 0;
    if (extra > SIZE_MAX - b->len) { b->oom = 1; return 0; }
    size_t need = b->len + extra;
    if (need <= b->cap) return 1;
    size_t ncap = b->cap ? b->cap : 256u;
    while (ncap < need) {
        if (ncap > SIZE_MAX / 2u) { ncap = need; break; }
        ncap *= 2u;
    }
    uint8_t *nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) { b->oom = 1; return 0; }
    b->data = nd; b->cap = ncap;
    return 1;
}
static void bc_buf_u8(bc_buf *b, uint8_t v) {
    if (bc_buf_reserve(b, 1)) b->data[b->len++] = v;
}
static void bc_buf_u32(bc_buf *b, uint32_t v) {
    if (bc_buf_reserve(b, 4)) {
        memcpy(b->data + b->len, &v, 4); b->len += 4;
    }
}
static void bc_buf_i32(bc_buf *b, int32_t v) {
    if (bc_buf_reserve(b, 4)) {
        memcpy(b->data + b->len, &v, 4); b->len += 4;
    }
}
static void bc_buf_f64(bc_buf *b, double v) {
    if (bc_buf_reserve(b, 8)) {
        memcpy(b->data + b->len, &v, 8); b->len += 8;
    }
}
static void bc_buf_bytes(bc_buf *b, const void *p, size_t n) {
    if (n == 0) return;
    if (bc_buf_reserve(b, n)) {
        memcpy(b->data + b->len, p, n); b->len += n;
    }
}

/* ---- Strict UTF-8 <-> UTF-16 ---- */
static int utf16_to_utf8_buf(const dna_char *src, size_t units, bc_buf *out) {
    size_t i = 0;
    while (i < units) {
        uint32_t cp = src[i++];
        if (cp >= 0xD800u && cp <= 0xDBFFu) {
            if (i >= units) return 0;
            uint32_t lo = src[i++];
            if (lo < 0xDC00u || lo > 0xDFFFu) return 0;
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
        } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
            return 0;
        }
        if (cp < 0x80u) {
            bc_buf_u8(out, (uint8_t)cp);
        } else if (cp < 0x800u) {
            bc_buf_u8(out, (uint8_t)(0xC0u | (cp >> 6)));
            bc_buf_u8(out, (uint8_t)(0x80u | (cp & 0x3Fu)));
        } else if (cp < 0x10000u) {
            bc_buf_u8(out, (uint8_t)(0xE0u | (cp >> 12)));
            bc_buf_u8(out, (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu)));
            bc_buf_u8(out, (uint8_t)(0x80u | (cp & 0x3Fu)));
        } else {
            bc_buf_u8(out, (uint8_t)(0xF0u | (cp >> 18)));
            bc_buf_u8(out, (uint8_t)(0x80u | ((cp >> 12) & 0x3Fu)));
            bc_buf_u8(out, (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu)));
            bc_buf_u8(out, (uint8_t)(0x80u | (cp & 0x3Fu)));
        }
    }
    return !out->oom;
}

static int utf8_decode_one(const uint8_t *s, size_t n, size_t *pos, uint32_t *cp) {
    size_t i = *pos;
    if (i >= n) return 0;
    uint8_t b0 = s[i];
    if (b0 < 0x80u) { *cp = b0; *pos = i + 1; return 1; }
    if ((b0 & 0xE0u) == 0xC0u) {
        if (i + 1 >= n) return 0;
        uint8_t b1 = s[i + 1];
        if ((b1 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
        if (v < 0x80u) return 0;
        *cp = v; *pos = i + 2; return 1;
    }
    if ((b0 & 0xF0u) == 0xE0u) {
        if (i + 2 >= n) return 0;
        uint8_t b1 = s[i + 1], b2 = s[i + 2];
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x0Fu) << 12) | ((uint32_t)(b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
        if (v < 0x800u || (v >= 0xD800u && v <= 0xDFFFu)) return 0;
        *cp = v; *pos = i + 3; return 1;
    }
    if ((b0 & 0xF8u) == 0xF0u) {
        if (i + 3 >= n) return 0;
        uint8_t b1 = s[i + 1], b2 = s[i + 2], b3 = s[i + 3];
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x07u) << 18) | ((uint32_t)(b1 & 0x3Fu) << 12) | ((uint32_t)(b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
        if (v < 0x10000u || v > 0x10FFFFu) return 0;
        *cp = v; *pos = i + 4; return 1;
    }
    return 0;
}

static dna_char *dup_utf8_as_utf16(const uint8_t *s, size_t n, uint32_t *out_units) {
    size_t cap = n + 1u;
    dna_char *buf = (dna_char *)malloc(cap * sizeof(dna_char));
    if (!buf) return NULL;
    size_t pos = 0, w = 0;
    while (pos < n) {
        uint32_t cp = 0;
        if (!utf8_decode_one(s, n, &pos, &cp)) { cp = 0xFFFDu; pos++; }
        if (w + 2u >= cap) {
            cap = cap * 2u + 4u;
            dna_char *nb = (dna_char *)realloc(buf, cap * sizeof(dna_char));
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        if (cp <= 0xFFFFu) {
            buf[w++] = (dna_char)cp;
        } else {
            uint32_t x = cp - 0x10000u;
            buf[w++] = (dna_char)(0xD800u + (x >> 10));
            buf[w++] = (dna_char)(0xDC00u + (x & 0x3FFu));
        }
    }
    buf[w] = 0;
    if (out_units) *out_units = (uint32_t)w;
    return buf;
}

/* ---- C-owned dna_engine & dna_formula ---- */
typedef struct bc_udf {
    char *name;
    size_t name_len;
    dna_function fn;
    void *user;
} bc_udf;

typedef struct bc_cell_entry {
    char *addr;
    size_t addr_len;
    bc_buf wire;
} bc_cell_entry;

typedef struct bc_name_entry {
    char *name;
    size_t name_len;
    char *text;
    size_t text_len;
} bc_name_entry;

struct dna_engine {
    uint64_t owner_thread;
    uint32_t date_1904;
    double now;
    uint64_t seed;
    uint32_t processor;
    dna_char *last_error;
    bc_udf *udfs;
    size_t udf_count;
    struct dna_formula **formulas;
    size_t formula_count;
};

struct dna_formula {
    dna_engine *engine;
    char *text;
    size_t text_len;
    char *place;
    size_t place_len;
    bc_cell_entry *cells;
    size_t cell_count;
    bc_name_entry *names;
    size_t name_count;
};

struct dna_call_context {
    dna_value answered;
    int has_answer;
};

static void set_error(dna_engine *e, const char *msg) {
    if (!e) return;
    free(e->last_error);
    e->last_error = dup_utf8_as_utf16((const uint8_t *)msg, strlen(msg), NULL);
}

static int check_thread(dna_engine *e) {
    if (!e) return DNA_BAD_ARGUMENT;
    if (e->owner_thread != bc_current_thread_id()) {
        return DNA_WRONG_THREAD;
    }
    return DNA_OK;
}

/* ---- Encode incoming dna_value to wire ---- */
static int encode_dna_value(const dna_value *v, bc_buf *b) {
    if (!v) return 0;
    switch (v->kind) {
        case DNA_EMPTY: bc_buf_u8(b, 0); return 1;
        case DNA_NUMBER: bc_buf_u8(b, 1); bc_buf_f64(b, v->as.number); return 1;
        case DNA_TEXT: {
            bc_buf t; bc_buf_init(&t);
            if (v->length > 0 && !v->as.text) { bc_buf_free(&t); return 0; }
            if (v->length > 0 && !utf16_to_utf8_buf(v->as.text, v->length, &t)) { bc_buf_free(&t); return 0; }
            bc_buf_u8(b, 2);
            bc_buf_u32(b, (uint32_t)t.len);
            bc_buf_bytes(b, t.data, t.len);
            bc_buf_free(&t);
            return 1;
        }
        case DNA_BOOL: bc_buf_u8(b, 3); bc_buf_u8(b, v->as.integer ? 1 : 0); return 1;
        case DNA_ERROR: bc_buf_u8(b, 4); bc_buf_i32(b, (int32_t)v->as.integer); return 1;
        case DNA_ARRAY:
        case DNA_RANGE: {
            const dna_table *tbl = v->as.array;
            if (!tbl) return 0;
            uint64_t total = (uint64_t)tbl->rows * (uint64_t)tbl->columns;
            if (total > BC_MAX_CELLS) return 0;
            if (total > 0 && !tbl->cells) return 0;
            bc_buf_u8(b, 5);
            bc_buf_u32(b, tbl->rows);
            bc_buf_u32(b, tbl->columns);
            for (uint64_t i = 0; i < total; i++) {
                if (!encode_dna_value(&tbl->cells[i], b)) return 0;
            }
            return 1;
        }
        case DNA_MISSING: bc_buf_u8(b, 6); return 1;
        default: return 0;
    }
}

/* ---- Decode wire to C-allocated dna_table ---- */
static void free_value_inner(dna_value *v) {
    if (v->kind == DNA_TEXT && v->as.text) {
        free((void *)v->as.text);
    } else if ((v->kind == DNA_ARRAY || v->kind == DNA_RANGE) && v->as.array) {
        bc_c_dna_free(v->as.array);
    }
}

static int decode_value(const uint8_t *buf, size_t len, size_t *pos, dna_value *out) {
    memset(out, 0, sizeof(*out));
    if (*pos >= len) return 0;
    uint8_t tag = buf[(*pos)++];
    switch (tag) {
        case 0: out->kind = DNA_EMPTY; return 1;
        case 1: {
            if (*pos + 8 > len) return 0;
            double d = 0.0;
            memcpy(&d, buf + *pos, 8); *pos += 8;
            out->kind = DNA_NUMBER; out->as.number = d; return 1;
        }
        case 2: {
            if (*pos + 4 > len) return 0;
            uint32_t sl = 0; memcpy(&sl, buf + *pos, 4); *pos += 4;
            if (*pos + sl > len) return 0;
            uint32_t u16_len = 0;
            dna_char *s = dup_utf8_as_utf16(buf + *pos, sl, &u16_len);
            *pos += sl;
            if (!s) return 0;
            out->kind = DNA_TEXT; out->length = u16_len; out->as.text = s; return 1;
        }
        case 3: {
            if (*pos >= len) return 0;
            out->kind = DNA_BOOL; out->as.integer = buf[(*pos)++] ? 1 : 0; return 1;
        }
        case 4: {
            if (*pos + 4 > len) return 0;
            int32_t ec = 0; memcpy(&ec, buf + *pos, 4); *pos += 4;
            out->kind = DNA_ERROR; out->as.integer = ec; return 1;
        }
        case 5: {
            if (*pos + 8 > len) return 0;
            uint32_t rows = 0, cols = 0;
            memcpy(&rows, buf + *pos, 4); *pos += 4;
            memcpy(&cols, buf + *pos, 4); *pos += 4;
            uint64_t total = (uint64_t)rows * (uint64_t)cols;
            if (total > BC_MAX_CELLS) return 0;
            dna_table *t = (dna_table *)malloc(sizeof(dna_table));
            if (!t) return 0;
            t->rows = rows; t->columns = cols;
            dna_value *cells = total ? (dna_value *)calloc((size_t)total, sizeof(dna_value)) : NULL;
            if (total && !cells) { free(t); return 0; }
            for (uint64_t i = 0; i < total; i++) {
                if (!decode_value(buf, len, pos, &cells[i])) {
                    for (uint64_t j = 0; j < i; j++) free_value_inner(&cells[j]);
                    free(cells); free(t); return 0;
                }
            }
            t->cells = cells;
            out->kind = DNA_ARRAY; out->as.array = t; return 1;
        }
        case 6: out->kind = DNA_MISSING; return 1;
        case 7: {
            if (*pos + 4 > len) return 0;
            uint32_t sl = 0; memcpy(&sl, buf + *pos, 4); *pos += 4;
            if (*pos + sl > len) return 0;
            uint32_t u16_len = 0;
            dna_char *s = dup_utf8_as_utf16(buf + *pos, sl, &u16_len);
            *pos += sl;
            if (!s) return 0;
            out->kind = DNA_ERROR; out->length = u16_len; out->as.integer = 2015;
            free(s);
            return 2; /* signal NOT_MODELLED */
        }
        default: return 0;
    }
}

static int decode_table(const uint8_t *buf, size_t len, const dna_table **answer, dna_engine *e) {
    size_t pos = 0;
    if (len < 8) return DNA_FAILED;
    uint32_t rows = 0, cols = 0;
    memcpy(&rows, buf + pos, 4); pos += 4;
    memcpy(&cols, buf + pos, 4); pos += 4;
    uint64_t total = (uint64_t)rows * (uint64_t)cols;
    if (total > BC_MAX_CELLS) return DNA_REFUSED;
    dna_table *t = (dna_table *)malloc(sizeof(dna_table));
    if (!t) return DNA_FAILED;
    t->rows = rows; t->columns = cols;
    dna_value *cells = total ? (dna_value *)calloc((size_t)total, sizeof(dna_value)) : NULL;
    if (total && !cells) { free(t); return DNA_FAILED; }
    int saw_nm = 0;
    for (uint64_t i = 0; i < total; i++) {
        int rc = decode_value(buf, len, &pos, &cells[i]);
        if (rc == 0) {
            for (uint64_t j = 0; j < i; j++) free_value_inner(&cells[j]);
            free(cells); free(t); return DNA_FAILED;
        }
        if (rc == 2) saw_nm = 1;
    }
    t->cells = cells;
    if (saw_nm) {
        for (uint64_t i = 0; i < total; i++) free_value_inner(&cells[i]);
        free(cells); free(t);
        set_error(e, "not modeled in BloodCell");
        return DNA_NOT_MODELLED;
    }
    *answer = t;
    return DNA_OK;
}

/* ---- Public C ABI ---- */
uint32_t DNA_API bc_c_dna_version(void) { return 1u; }

size_t DNA_API bc_c_dna_length(const dna_char *text) {
    if (!text) return 0;
    size_t n = 0;
    while (text[n] != 0) n++;
    return n;
}

void DNA_API bc_c_dna_copy(void *to, const void *from, size_t size) {
    if (!to || !from || size == 0) return;
    memmove(to, from, size);
}

int32_t DNA_API bc_c_dna_from_utf8(const char *from, dna_char *to, size_t room, size_t *length) {
    if (!from) return DNA_BAD_ARGUMENT;
    size_t n = strlen(from);
    size_t pos = 0, need = 0;
    while (pos < n) {
        uint32_t cp = 0;
        if (!utf8_decode_one((const uint8_t *)from, n, &pos, &cp)) return DNA_REFUSED;
        need += (cp > 0xFFFFu) ? 2u : 1u;
    }
    if (length) *length = need;
    if (room == 0) return DNA_OK;
    if (!to) return DNA_BAD_ARGUMENT;
    if (room < need + 1u) { to[0] = 0; return DNA_BAD_ARGUMENT; }
    pos = 0; size_t w = 0;
    while (pos < n) {
        uint32_t cp = 0;
        utf8_decode_one((const uint8_t *)from, n, &pos, &cp);
        if (cp <= 0xFFFFu) { to[w++] = (dna_char)cp; }
        else {
            uint32_t x = cp - 0x10000u;
            to[w++] = (dna_char)(0xD800u + (x >> 10));
            to[w++] = (dna_char)(0xDC00u + (x & 0x3FFu));
        }
    }
    to[w] = 0;
    return DNA_OK;
}

int32_t DNA_API bc_c_dna_to_utf8(const dna_char *from, size_t units, char *to, size_t room, size_t *length) {
    if (!from && units > 0) return DNA_BAD_ARGUMENT;
    bc_buf tmp; bc_buf_init(&tmp);
    if (!utf16_to_utf8_buf(from, units, &tmp)) { bc_buf_free(&tmp); return DNA_REFUSED; }
    if (length) *length = tmp.len;
    if (room == 0) { bc_buf_free(&tmp); return DNA_OK; }
    if (!to) { bc_buf_free(&tmp); return DNA_BAD_ARGUMENT; }
    if (room < tmp.len + 1u) { to[0] = 0; bc_buf_free(&tmp); return DNA_BAD_ARGUMENT; }
    if (tmp.len) memcpy(to, tmp.data, tmp.len);
    to[tmp.len] = 0;
    bc_buf_free(&tmp);
    return DNA_OK;
}

int32_t DNA_API bc_c_dna_engine_new(const dna_settings *settings, dna_engine **engine) {
    if (!engine) return DNA_BAD_ARGUMENT;
    dna_engine *e = (dna_engine *)calloc(1, sizeof(dna_engine));
    if (!e) return DNA_FAILED;
    e->owner_thread = bc_current_thread_id();
    e->processor = DNA_PROCESSOR_AMD;
    if (settings) {
        if (settings->size >= sizeof(uint32_t) * 2u) e->date_1904 = settings->date_1904;
        if (settings->size >= 24u) e->now = settings->now;
        if (settings->size >= 32u) e->seed = settings->seed;
        if (settings->size >= 36u && settings->processor != 0u) e->processor = settings->processor;
    }
    *engine = e;
    return DNA_OK;
}

static void free_formula_inner(dna_formula *f) {
    free(f->text); free(f->place);
    for (size_t i = 0; i < f->cell_count; i++) {
        free(f->cells[i].addr);
        bc_buf_free(&f->cells[i].wire);
    }
    free(f->cells);
    for (size_t i = 0; i < f->name_count; i++) {
        free(f->names[i].name);
        free(f->names[i].text);
    }
    free(f->names);
    free(f);
}

void DNA_API bc_c_dna_engine_free(dna_engine *engine) {
    if (!engine) return;
    for (size_t i = 0; i < engine->formula_count; i++) {
        if (engine->formulas[i]) free_formula_inner(engine->formulas[i]);
    }
    free(engine->formulas);
    for (size_t i = 0; i < engine->udf_count; i++) free(engine->udfs[i].name);
    free(engine->udfs);
    free(engine->last_error);
    free(engine);
}

uint32_t DNA_API bc_c_dna_processor(const dna_engine *engine) {
    if (!engine) return 0u;
    return engine->processor == 0u ? DNA_PROCESSOR_AMD : engine->processor;
}

const dna_char *DNA_API bc_c_dna_last_error(const dna_engine *engine) {
    static const dna_char empty[1] = { 0 };
    if (!engine || !engine->last_error) return empty;
    return engine->last_error;
}

void DNA_API bc_c_dna_free(const dna_table *answer) {
    if (!answer) return;
    uint64_t total = (uint64_t)answer->rows * (uint64_t)answer->columns;
    dna_value *cells = (dna_value *)answer->cells;
    if (cells) {
        for (uint64_t i = 0; i < total; i++) free_value_inner(&cells[i]);
        free(cells);
    }
    free((void *)answer);
}

static char *dup_buf_cstr(bc_buf *b, size_t *out_len) {
    char *s = (char *)malloc(b->len + 1u);
    if (!s) return NULL;
    if (b->len) memcpy(s, b->data, b->len);
    s[b->len] = 0;
    if (out_len) *out_len = b->len;
    return s;
}

static int run_udf_if_registered(dna_engine *e, const char *name_utf8, const dna_value *args, uint32_t count, const dna_table **answer) {
    for (size_t i = 0; i < e->udf_count; i++) {
        size_t nl = strlen(name_utf8);
        if (e->udfs[i].name_len == nl && strncasecmp(e->udfs[i].name, name_utf8, nl) == 0) {
            dna_call_context ctx; memset(&ctx, 0, sizeof(ctx));
            e->udfs[i].fn(e->udfs[i].user, &ctx, args, count);
            dna_table *t = (dna_table *)malloc(sizeof(dna_table));
            dna_value *cell = (dna_value *)calloc(1, sizeof(dna_value));
            if (!t || !cell) { free(t); free(cell); return DNA_FAILED; }
            if (ctx.has_answer) {
                cell[0] = ctx.answered;
                if (cell[0].kind == DNA_TEXT && cell[0].as.text) {
                    dna_char *cp = (dna_char *)malloc(((size_t)cell[0].length + 1u) * sizeof(dna_char));
                    if (cp) {
                        memcpy(cp, cell[0].as.text, (size_t)cell[0].length * sizeof(dna_char));
                        cp[cell[0].length] = 0;
                        cell[0].as.text = cp;
                    }
                }
            } else {
                cell[0].kind = DNA_ERROR; cell[0].as.integer = 2015;
            }
            t->rows = 1; t->columns = 1; t->cells = cell;
            *answer = t;
            return DNA_OK;
        }
    }
    return -1;
}

int32_t DNA_API bc_c_dna_call(dna_engine *engine, const dna_char *function, const dna_value *arguments, uint32_t count, const dna_table **answer) {
    int tc = check_thread(engine);
    if (tc != DNA_OK) return tc;
    if (!function || !answer || (count > 0 && !arguments)) return DNA_BAD_ARGUMENT;
    bc_buf fn_b; bc_buf_init(&fn_b);
    if (!utf16_to_utf8_buf(function, bc_c_dna_length(function), &fn_b)) { bc_buf_free(&fn_b); return DNA_REFUSED; }
    char *fn_c = dup_buf_cstr(&fn_b, NULL);
    int udf_rc = fn_c ? run_udf_if_registered(engine, fn_c, arguments, count, answer) : -1;
    free(fn_c);
    if (udf_rc >= 0) { bc_buf_free(&fn_b); return udf_rc; }
    bc_buf args_b; bc_buf_init(&args_b);
    bc_buf_u32(&args_b, count);
    for (uint32_t i = 0; i < count; i++) {
        if (!encode_dna_value(&arguments[i], &args_b)) {
            bc_buf_free(&fn_b); bc_buf_free(&args_b); return DNA_BAD_ARGUMENT;
        }
    }
    size_t cap = BC_WIRE_INIT_CAP, out_len = 0;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) { bc_buf_free(&fn_b); bc_buf_free(&args_b); return DNA_FAILED; }
    int32_t rc = bc_ffi_eval_call(engine->date_1904, engine->now, engine->seed, engine->processor,
        fn_b.data, fn_b.len, args_b.data, args_b.len, out, cap, &out_len);
    if (rc == -2 && out_len > cap) {
        uint8_t *nd = (uint8_t *)realloc(out, out_len);
        if (!nd) { free(out); bc_buf_free(&fn_b); bc_buf_free(&args_b); return DNA_FAILED; }
        out = nd; cap = out_len;
        rc = bc_ffi_eval_call(engine->date_1904, engine->now, engine->seed, engine->processor,
            fn_b.data, fn_b.len, args_b.data, args_b.len, out, cap, &out_len);
    }
    bc_buf_free(&fn_b); bc_buf_free(&args_b);
    if (rc == 0) rc = decode_table(out, out_len, answer, engine);
    else rc = DNA_FAILED;
    free(out);
    return rc;
}

static int32_t run_editor(dna_engine *engine, uint32_t op, const dna_char *text, uint32_t caret, const dna_table **answer) {
    int tc = check_thread(engine);
    if (tc != DNA_OK) return tc;
    if (!answer) return DNA_BAD_ARGUMENT;
    bc_buf tb; bc_buf_init(&tb);
    if (text && !utf16_to_utf8_buf(text, bc_c_dna_length(text), &tb)) { bc_buf_free(&tb); return DNA_REFUSED; }
    size_t cap = 16384u, out_len = 0;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) { bc_buf_free(&tb); return DNA_FAILED; }
    int32_t rc = bc_ffi_editor_op(op, tb.data ? tb.data : (const uint8_t *)"", tb.len, caret, out, cap, &out_len);
    if (rc == -2 && out_len > cap) {
        uint8_t *nd = (uint8_t *)realloc(out, out_len);
        if (!nd) { free(out); bc_buf_free(&tb); return DNA_FAILED; }
        out = nd; cap = out_len;
        rc = bc_ffi_editor_op(op, tb.data ? tb.data : (const uint8_t *)"", tb.len, caret, out, cap, &out_len);
    }
    bc_buf_free(&tb);
    if (rc == 0) rc = decode_table(out, out_len, answer, engine);
    else rc = DNA_FAILED;
    free(out);
    return rc;
}

int32_t DNA_API bc_c_dna_functions(dna_engine *engine, const dna_table **answer) {
    return run_editor(engine, 0u, NULL, 0u, answer);
}
int32_t DNA_API bc_c_dna_parameters(dna_engine *engine, const dna_char *function, const dna_table **answer) {
    if (!function) return DNA_BAD_ARGUMENT;
    return run_editor(engine, 4u, function, 0u, answer);
}
int32_t DNA_API bc_c_dna_complete(dna_engine *engine, const dna_char *text, uint32_t caret, const dna_table **answer) {
    if (!text) return DNA_BAD_ARGUMENT;
    return run_editor(engine, 1u, text, caret, answer);
}
int32_t DNA_API bc_c_dna_call_at(dna_engine *engine, const dna_char *text, uint32_t caret, const dna_table **answer) {
    if (!text) return DNA_BAD_ARGUMENT;
    return run_editor(engine, 2u, text, caret, answer);
}
int32_t DNA_API bc_c_dna_highlight(dna_engine *engine, const dna_char *text, const dna_table **answer) {
    if (!text) return DNA_BAD_ARGUMENT;
    return run_editor(engine, 3u, text, 0u, answer);
}

int32_t DNA_API bc_c_dna_formula_new(dna_engine *engine, const dna_char *text, dna_formula **formula) {
    int tc = check_thread(engine);
    if (tc != DNA_OK) return tc;
    if (!text || !formula) return DNA_BAD_ARGUMENT;
    bc_buf tb; bc_buf_init(&tb);
    if (!utf16_to_utf8_buf(text, bc_c_dna_length(text), &tb)) { bc_buf_free(&tb); return DNA_REFUSED; }
    dna_formula *f = (dna_formula *)calloc(1, sizeof(dna_formula));
    if (!f) { bc_buf_free(&tb); return DNA_FAILED; }
    f->engine = engine;
    f->text = dup_buf_cstr(&tb, &f->text_len);
    bc_buf_free(&tb);
    dna_formula **nf = (dna_formula **)realloc(engine->formulas, (engine->formula_count + 1u) * sizeof(dna_formula *));
    if (!nf) { free_formula_inner(f); return DNA_FAILED; }
    engine->formulas = nf;
    engine->formulas[engine->formula_count++] = f;
    *formula = f;
    return DNA_OK;
}

void DNA_API bc_c_dna_formula_free(dna_formula *formula) {
    if (!formula) return;
    dna_engine *e = formula->engine;
    if (e) {
        for (size_t i = 0; i < e->formula_count; i++) {
            if (e->formulas[i] == formula) { e->formulas[i] = NULL; break; }
        }
    }
    free_formula_inner(formula);
}

int32_t DNA_API bc_c_dna_formula_text(dna_formula *formula, const dna_char *text) {
    if (!formula || !text) return DNA_BAD_ARGUMENT;
    int tc = check_thread(formula->engine); if (tc != DNA_OK) return tc;
    bc_buf tb; bc_buf_init(&tb);
    if (!utf16_to_utf8_buf(text, bc_c_dna_length(text), &tb)) { bc_buf_free(&tb); return DNA_REFUSED; }
    free(formula->text);
    formula->text = dup_buf_cstr(&tb, &formula->text_len);
    bc_buf_free(&tb);
    return DNA_OK;
}

int32_t DNA_API bc_c_dna_formula_place(dna_formula *formula, const dna_char *address) {
    if (!formula || !address) return DNA_BAD_ARGUMENT;
    int tc = check_thread(formula->engine); if (tc != DNA_OK) return tc;
    bc_buf tb; bc_buf_init(&tb);
    if (!utf16_to_utf8_buf(address, bc_c_dna_length(address), &tb)) { bc_buf_free(&tb); return DNA_REFUSED; }
    free(formula->place);
    formula->place = dup_buf_cstr(&tb, &formula->place_len);
    bc_buf_free(&tb);
    return DNA_OK;
}

int32_t DNA_API bc_c_dna_formula_set(dna_formula *formula, const dna_char *address, const dna_value *cells, uint32_t count) {
    if (!formula || !address || (count > 0 && !cells)) return DNA_BAD_ARGUMENT;
    int tc = check_thread(formula->engine); if (tc != DNA_OK) return tc;
    bc_buf ab; bc_buf_init(&ab);
    if (!utf16_to_utf8_buf(address, bc_c_dna_length(address), &ab)) { bc_buf_free(&ab); return DNA_REFUSED; }
    bc_buf wb; bc_buf_init(&wb);
    bc_buf_u32(&wb, count);
    for (uint32_t i = 0; i < count; i++) {
        if (!encode_dna_value(&cells[i], &wb)) { bc_buf_free(&ab); bc_buf_free(&wb); return DNA_BAD_ARGUMENT; }
    }
    bc_cell_entry *nc = (bc_cell_entry *)realloc(formula->cells, (formula->cell_count + 1u) * sizeof(bc_cell_entry));
    if (!nc) { bc_buf_free(&ab); bc_buf_free(&wb); return DNA_FAILED; }
    formula->cells = nc;
    formula->cells[formula->cell_count].addr = dup_buf_cstr(&ab, &formula->cells[formula->cell_count].addr_len);
    formula->cells[formula->cell_count].wire = wb;
    formula->cell_count++;
    bc_buf_free(&ab);
    return DNA_OK;
}

int32_t DNA_API bc_c_dna_formula_name(dna_formula *formula, const dna_char *name, const dna_char *text) {
    if (!formula || !name || !text) return DNA_BAD_ARGUMENT;
    int tc = check_thread(formula->engine); if (tc != DNA_OK) return tc;
    bc_buf nb, tb; bc_buf_init(&nb); bc_buf_init(&tb);
    if (!utf16_to_utf8_buf(name, bc_c_dna_length(name), &nb) || !utf16_to_utf8_buf(text, bc_c_dna_length(text), &tb)) {
        bc_buf_free(&nb); bc_buf_free(&tb); return DNA_REFUSED;
    }
    bc_name_entry *nn = (bc_name_entry *)realloc(formula->names, (formula->name_count + 1u) * sizeof(bc_name_entry));
    if (!nn) { bc_buf_free(&nb); bc_buf_free(&tb); return DNA_FAILED; }
    formula->names = nn;
    formula->names[formula->name_count].name = dup_buf_cstr(&nb, &formula->names[formula->name_count].name_len);
    formula->names[formula->name_count].text = dup_buf_cstr(&tb, &formula->names[formula->name_count].text_len);
    formula->name_count++;
    bc_buf_free(&nb); bc_buf_free(&tb);
    return DNA_OK;
}

static int32_t run_formula(dna_formula *f, uint32_t mode, const dna_char *extra, uint32_t sstart, uint32_t slen, const dna_table **answer) {
    if (!f || !answer) return DNA_BAD_ARGUMENT;
    dna_engine *e = f->engine;
    int tc = check_thread(e); if (tc != DNA_OK) return tc;
    bc_buf cells_b, names_b, extra_b;
    bc_buf_init(&cells_b); bc_buf_init(&names_b); bc_buf_init(&extra_b);
    bc_buf_u32(&cells_b, (uint32_t)f->cell_count);
    for (size_t i = 0; i < f->cell_count; i++) {
        bc_buf_u32(&cells_b, (uint32_t)f->cells[i].addr_len);
        bc_buf_bytes(&cells_b, f->cells[i].addr, f->cells[i].addr_len);
        bc_buf_bytes(&cells_b, f->cells[i].wire.data, f->cells[i].wire.len);
    }
    bc_buf_u32(&names_b, (uint32_t)f->name_count);
    for (size_t i = 0; i < f->name_count; i++) {
        bc_buf_u32(&names_b, (uint32_t)f->names[i].name_len);
        bc_buf_bytes(&names_b, f->names[i].name, f->names[i].name_len);
        bc_buf_u32(&names_b, (uint32_t)f->names[i].text_len);
        bc_buf_bytes(&names_b, f->names[i].text, f->names[i].text_len);
    }
    if (extra && !utf16_to_utf8_buf(extra, bc_c_dna_length(extra), &extra_b)) {
        bc_buf_free(&cells_b); bc_buf_free(&names_b); bc_buf_free(&extra_b); return DNA_REFUSED;
    }
    size_t cap = 16384u, out_len = 0;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) { bc_buf_free(&cells_b); bc_buf_free(&names_b); bc_buf_free(&extra_b); return DNA_FAILED; }
    int32_t rc = bc_ffi_eval_formula(e->date_1904, e->now, e->seed, e->processor, mode,
        (const uint8_t *)(f->text ? f->text : ""), f->text_len,
        (const uint8_t *)(f->place ? f->place : ""), f->place_len,
        cells_b.data, cells_b.len, names_b.data, names_b.len,
        extra_b.data ? extra_b.data : (const uint8_t *)"", extra_b.len,
        sstart, slen, out, cap, &out_len);
    if (rc == -2 && out_len > cap) {
        uint8_t *nd = (uint8_t *)realloc(out, out_len);
        if (!nd) { free(out); bc_buf_free(&cells_b); bc_buf_free(&names_b); bc_buf_free(&extra_b); return DNA_FAILED; }
        out = nd; cap = out_len;
        rc = bc_ffi_eval_formula(e->date_1904, e->now, e->seed, e->processor, mode,
            (const uint8_t *)(f->text ? f->text : ""), f->text_len,
            (const uint8_t *)(f->place ? f->place : ""), f->place_len,
            cells_b.data, cells_b.len, names_b.data, names_b.len,
            extra_b.data ? extra_b.data : (const uint8_t *)"", extra_b.len,
            sstart, slen, out, cap, &out_len);
    }
    bc_buf_free(&cells_b); bc_buf_free(&names_b); bc_buf_free(&extra_b);
    if (rc == 0) rc = decode_table(out, out_len, answer, e);
    else if (rc == 2) rc = DNA_REFUSED;
    else rc = DNA_FAILED;
    free(out);
    return rc;
}

int32_t DNA_API bc_c_dna_formula_value(dna_formula *formula, const dna_table **answer) {
    return run_formula(formula, 0u, NULL, 0u, 0u, answer);
}
int32_t DNA_API bc_c_dna_formula_shown(dna_formula *formula, const dna_char *format, const dna_table **answer) {
    if (!format) return DNA_BAD_ARGUMENT;
    return run_formula(formula, 1u, format, 0u, 0u, answer);
}
int32_t DNA_API bc_c_dna_formula_problems(dna_formula *formula, const dna_table **answer) {
    return run_formula(formula, 2u, NULL, 0u, 0u, answer);
}
int32_t DNA_API bc_c_dna_formula_steps(dna_formula *formula, const dna_table **answer) {
    return run_formula(formula, 3u, NULL, 0u, 0u, answer);
}
int32_t DNA_API bc_c_dna_formula_part(dna_formula *formula, uint32_t start, uint32_t length, const dna_table **answer) {
    return run_formula(formula, 4u, NULL, start, length, answer);
}
int32_t DNA_API bc_c_dna_formula_reads(dna_formula *formula, const dna_table **answer) {
    return run_formula(formula, 5u, NULL, 0u, 0u, answer);
}

int32_t DNA_API bc_c_dna_define(dna_engine *engine, const dna_char *name, dna_function function, void *user) {
    int tc = check_thread(engine); if (tc != DNA_OK) return tc;
    if (!name || !function) return DNA_BAD_ARGUMENT;
    bc_buf nb; bc_buf_init(&nb);
    if (!utf16_to_utf8_buf(name, bc_c_dna_length(name), &nb)) { bc_buf_free(&nb); return DNA_REFUSED; }
    bc_udf *nu = (bc_udf *)realloc(engine->udfs, (engine->udf_count + 1u) * sizeof(bc_udf));
    if (!nu) { bc_buf_free(&nb); return DNA_FAILED; }
    engine->udfs = nu;
    engine->udfs[engine->udf_count].name = dup_buf_cstr(&nb, &engine->udfs[engine->udf_count].name_len);
    engine->udfs[engine->udf_count].fn = function;
    engine->udfs[engine->udf_count].user = user;
    engine->udf_count++;
    bc_buf_free(&nb);
    return DNA_OK;
}

void DNA_API bc_c_dna_answer(dna_call_context *call, const dna_value *value) {
    if (!call || !value) return;
    call->answered = *value;
    call->has_answer = 1;
}
