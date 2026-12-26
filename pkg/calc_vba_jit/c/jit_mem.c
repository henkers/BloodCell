/* Audited minimal W^X executable code arena for BloodCell's native VBA JIT.
 * Enforces strict write-xor-execute (RW during copy, RX before call) and explicit
 * `munmap` free on drop — eliminating Rust Review C-35 `Box::leak`.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
static void *wx_alloc(const uint8_t *code, size_t len, size_t *mapped_len) {
    if (!code || len == 0) return NULL;
    void *p = VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!p) return NULL;
    memcpy(p, code, len);
    DWORD old_prot = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READ, &old_prot)) {
        VirtualFree(p, 0, MEM_RELEASE);
        return NULL;
    }
    FlushInstructionCache(GetCurrentProcess(), p, len);
    if (mapped_len) *mapped_len = len;
    return p;
}
static void wx_free(void *p, size_t mapped_len) {
    (void)mapped_len;
    if (p) VirtualFree(p, 0, MEM_RELEASE);
}
#else
#include <sys/mman.h>
#include <unistd.h>
static void *wx_alloc(const uint8_t *code, size_t len, size_t *mapped_len) {
    if (!code || len == 0) return NULL;
    long pg = sysconf(_SC_PAGESIZE);
    size_t page_sz = pg > 0 ? (size_t)pg : 4096u;
    size_t mlen = ((len + page_sz - 1u) / page_sz) * page_sz;
    void *p = mmap(NULL, mlen, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return NULL;
    memcpy(p, code, len);
    if (mprotect(p, mlen, PROT_READ | PROT_EXEC) != 0) {
        munmap(p, mlen);
        return NULL;
    }
#if defined(__aarch64__) || defined(__APPLE__)
    __builtin___clear_cache((char *)p, (char *)p + len);
#endif
    if (mapped_len) *mapped_len = mlen;
    return p;
}
static void wx_free(void *p, size_t mapped_len) {
    if (p && mapped_len > 0) munmap(p, mapped_len);
}
#endif

/* Architecture this process executes, fixed at compile time (so a translated x86-64
 * process correctly reports x86-64): 1 = x86-64, 2 = ARM64, 0 = no JIT backend. */
int32_t bc_jit_arch(void) {
#if defined(__x86_64__) || defined(_M_X64)
    return 1;
#elif defined(__aarch64__) || defined(_M_ARM64)
    return 2;
#else
    return 0;
#endif
}

typedef struct bc_jit_arena {
    void *rx;
    size_t mapped_len;
} bc_jit_arena;

void *bc_jit_alloc(const uint8_t *code, size_t len) {
    size_t mlen = 0;
    void *rx = wx_alloc(code, len, &mlen);
    if (!rx) return NULL;
    bc_jit_arena *a = (bc_jit_arena *)malloc(sizeof(bc_jit_arena));
    if (!a) { wx_free(rx, mlen); return NULL; }
    a->rx = rx;
    a->mapped_len = mlen;
    return a;
}

int64_t bc_jit_call_i64(void *handle, int64_t arg0, int64_t arg1) {
    if (!handle) return 0;
    bc_jit_arena *a = (bc_jit_arena *)handle;
    typedef int64_t (*jit_fn_t)(int64_t, int64_t);
    jit_fn_t fn = (jit_fn_t)a->rx;
    return fn(arg0, arg1);
}

void bc_jit_free(void *handle) {
    if (!handle) return;
    bc_jit_arena *a = (bc_jit_arena *)handle;
    wx_free(a->rx, a->mapped_len);
    free(a);
}
