/* Minimal audited C11 variadic Excel12/XLOPER12 shim + cross-platform dynamic loader
 * (`dlopen`/`dyld` on Linux/macOS, `LoadLibraryW` on Windows).
 * C cannot be avoided for the XLL SDK's C-variadic `Excel12(int xlfn, LPXLOPER12 res, int count, ...)`.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>

#if defined(_WIN32)
#include <windows.h>
void *bc_xll_open(const char *path) { return path ? (void *)LoadLibraryA(path) : NULL; }
void *bc_xll_sym(void *h, const char *name) { return (h && name) ? (void *)GetProcAddress((HMODULE)h, name) : NULL; }
void bc_xll_close(void *h) { if (h) FreeLibrary((HMODULE)h); }
#else
#include <dlfcn.h>
void *bc_xll_open(const char *path) { return path ? dlopen(path, RTLD_LAZY | RTLD_LOCAL) : NULL; }
void *bc_xll_sym(void *h, const char *name) { return (h && name) ? dlsym(h, name) : NULL; }
void bc_xll_close(void *h) { if (h) dlclose(h); }
#endif

/* Simplified XLOPER12 ABI subset matching Microsoft Excel XLL SDK public documentation. */
#define BC_XLTYPE_NUM   0x0001u
#define BC_XLTYPE_STR   0x0002u
#define BC_XLTYPE_BOOL  0x0004u
#define BC_XLTYPE_ERR   0x0010u
#define BC_XLTYPE_MISS  0x0080u
#define BC_XLTYPE_NIL   0x0100u

typedef struct bc_xloper12 {
    union {
        double num;
        int32_t boolean;
        int32_t err;
        uint16_t *str;
    } val;
    uint32_t xltype;
} bc_xloper12;

int32_t bc_xll_excel12v_stub(int32_t xlfn, bc_xloper12 *res, int32_t count, bc_xloper12 *const *opers) {
    (void)xlfn; (void)count; (void)opers;
    if (!res) return -1;
    res->xltype = BC_XLTYPE_ERR;
    res->val.err = 15; /* #VALUE! when host callback is unbound */
    return 0;
}

int32_t bc_xll_excel12(int32_t xlfn, bc_xloper12 *res, int32_t count, ...) {
    if (count < 0 || count > 255) return -1;
    bc_xloper12 *args[255];
    va_list ap;
    va_start(ap, count);
    for (int32_t i = 0; i < count; i++) {
        args[i] = va_arg(ap, bc_xloper12 *);
    }
    va_end(ap);
    return bc_xll_excel12v_stub(xlfn, res, count, args);
}

uint32_t bc_xll_abi_size(void) {
    return (uint32_t)sizeof(bc_xloper12);
}
