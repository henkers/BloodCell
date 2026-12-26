/* Minimal x87 hardware shim for BloodCell `--processor hardware` mode on x86/x86-64.
 * Fixes 2026-12-25 Baseline Review PR-4A:
 *   1. Executes `fnclex` before restoring caller's x87 control word (`fldcw`) so masked
 *      exceptions raised inside the x87 op cannot trigger #MF in native hosts.
 *   2. Guards `fptan` against C2=1 (|x| >= 2^63) returning NaN sentinel cleanly.
 *
 * MIT License — Copyright (c) 2026 DNA Kode, Inc.
 */
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t bytes[10];
} bc_ext80;

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define BC_HAS_X87 1
#else
#define BC_HAS_X87 0
#endif

int32_t bc_x87_supported(void) {
    return BC_HAS_X87;
}

#if BC_HAS_X87 && defined(__GNUC__)

static inline uint16_t enter_cw(uint16_t cw) {
    uint16_t save = 0;
    __asm__ __volatile__("fnstcw %0\n\tfldcw %1" : "=m"(save) : "m"(cw) : "memory");
    return save;
}

static inline void leave_cw(uint16_t save) {
    /* PR-4A fix: clear pending x87 exception flags before restoring caller CW. */
    __asm__ __volatile__("fnclex\n\tfldcw %0" : : "m"(save) : "memory");
}

double bc_x87_add_f64(double a, double b, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldl %1\n\tfaddl %2\n\tfstpl %0"
        : "=m"(res) : "m"(a), "m"(b) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

double bc_x87_sub_f64(double a, double b, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldl %1\n\tfsubl %2\n\tfstpl %0"
        : "=m"(res) : "m"(a), "m"(b) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

double bc_x87_mul_f64(double a, double b, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldl %1\n\tfmull %2\n\tfstpl %0"
        : "=m"(res) : "m"(a), "m"(b) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

double bc_x87_div_f64(double a, double b, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldl %1\n\tfdivl %2\n\tfstpl %0"
        : "=m"(res) : "m"(a), "m"(b) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

double bc_x87_sqrt_f64(double x, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldl %1\n\tfsqrt\n\tfstpl %0"
        : "=m"(res) : "m"(x) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

void bc_x87_ext_add(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfaddp\n\tfstpt (%0)"
        : : "r"(out), "r"(a), "r"(b) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_sub(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfsubrp %%st(0), %%st(1)\n\tfstpt (%0)"
        : : "r"(out), "r"(a), "r"(b) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_mul(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfmulp\n\tfstpt (%0)"
        : : "r"(out), "r"(a), "r"(b) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_div(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfdivrp %%st(0), %%st(1)\n\tfstpt (%0)"
        : : "r"(out), "r"(a), "r"(b) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_sqrt(const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfsqrt\n\tfstpt (%0)"
        : : "r"(out), "r"(x) : "memory", "st"
    );
    leave_cw(save);
}

void bc_x87_ext_rndint(const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfrndint\n\tfstpt (%0)"
        : : "r"(out), "r"(x) : "memory", "st"
    );
    leave_cw(save);
}

void bc_x87_ext_scale(const uint8_t *x, const uint8_t *k, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%2)\n\tfldt (%1)\n\tfscale\n\tfstpt (%0)\n\tfstp %%st(0)"
        : : "r"(out), "r"(x), "r"(k) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_f2xm1(const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tf2xm1\n\tfstpt (%0)"
        : : "r"(out), "r"(x) : "memory", "st"
    );
    leave_cw(save);
}

void bc_x87_ext_fyl2x(const uint8_t *y, const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfyl2x\n\tfstpt (%0)"
        : : "r"(out), "r"(y), "r"(x) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_fpatan(const uint8_t *y, const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfldt (%2)\n\tfpatan\n\tfstpt (%0)"
        : : "r"(out), "r"(y), "r"(x) : "memory", "st", "st(1)"
    );
    leave_cw(save);
}

void bc_x87_ext_tan(const uint8_t *x, uint16_t cw, uint8_t *out) {
    uint16_t sw = 0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%2)\n\tfptan\n\tfnstsw %0\n\ttestw $0x0400, %0\n\tjnz 1f\n\t"
        "fstp %%st(0)\n\tfstpt (%1)\n\tjmp 2f\n\t"
        "1:\n\tfstp %%st(0)\n\t"
        "2:"
        : "=&a"(sw) : "r"(out), "r"(x) : "memory", "st", "st(1)"
    );
    if (sw & 0x0400) {
        /* PR-4A fix: C2=1 means |x| >= 2^63; emit real indefinite QNaN. */
        static const uint8_t qnan[10] = {0,0,0,0,0,0,0,0xC0,0xFF,0xFF};
        memcpy(out, qnan, 10);
    }
    leave_cw(save);
}

double bc_x87_ext_to_f64(const uint8_t *x, uint16_t cw) {
    double res = 0.0;
    uint16_t save = enter_cw(cw);
    __asm__ __volatile__(
        "fldt (%1)\n\tfstpl %0"
        : "=m"(res) : "r"(x) : "memory", "st"
    );
    leave_cw(save);
    return res;
}

#else

/* Portable fallback / non-x86 / MSVC stub (software x87 handles these). */
double bc_x87_add_f64(double a, double b, uint16_t cw) { (void)cw; return a + b; }
double bc_x87_sub_f64(double a, double b, uint16_t cw) { (void)cw; return a - b; }
double bc_x87_mul_f64(double a, double b, uint16_t cw) { (void)cw; return a * b; }
double bc_x87_div_f64(double a, double b, uint16_t cw) { (void)cw; return a / b; }
double bc_x87_sqrt_f64(double x, uint16_t cw) { (void)cw; return x; }
void bc_x87_ext_add(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) { (void)a;(void)b;(void)cw;memset(out,0,10); }
void bc_x87_ext_sub(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) { (void)a;(void)b;(void)cw;memset(out,0,10); }
void bc_x87_ext_mul(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) { (void)a;(void)b;(void)cw;memset(out,0,10); }
void bc_x87_ext_div(const uint8_t *a, const uint8_t *b, uint16_t cw, uint8_t *out) { (void)a;(void)b;(void)cw;memset(out,0,10); }
void bc_x87_ext_sqrt(const uint8_t *x, uint16_t cw, uint8_t *out) { (void)x;(void)cw;memset(out,0,10); }
void bc_x87_ext_rndint(const uint8_t *x, uint16_t cw, uint8_t *out) { (void)x;(void)cw;memset(out,0,10); }
void bc_x87_ext_scale(const uint8_t *x, const uint8_t *k, uint16_t cw, uint8_t *out) { (void)x;(void)k;(void)cw;memset(out,0,10); }
void bc_x87_ext_f2xm1(const uint8_t *x, uint16_t cw, uint8_t *out) { (void)x;(void)cw;memset(out,0,10); }
void bc_x87_ext_fyl2x(const uint8_t *y, const uint8_t *x, uint16_t cw, uint8_t *out) { (void)y;(void)x;(void)cw;memset(out,0,10); }
void bc_x87_ext_fpatan(const uint8_t *y, const uint8_t *x, uint16_t cw, uint8_t *out) { (void)y;(void)x;(void)cw;memset(out,0,10); }
void bc_x87_ext_tan(const uint8_t *x, uint16_t cw, uint8_t *out) { (void)x;(void)cw;memset(out,0,10); }
double bc_x87_ext_to_f64(const uint8_t *x, uint16_t cw) { (void)x;(void)cw;return 0.0; }

#endif
