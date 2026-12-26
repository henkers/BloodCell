#include "dnacalc_formulas.h"

#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static void DNA_API udf_triple(void *user, dna_call_context *call, const dna_value *args, uint32_t count) {
    (void)user;
    if (count == 1 && args[0].kind == DNA_NUMBER) {
        dna_value v = dna_number(args[0].as.number * 3.0);
        dna_answer(call, &v);
    }
}

static void *wrong_thread_fn(void *arg) {
    dna_engine *e = (dna_engine *)arg;
    const dna_table *ans = NULL;
    int32_t rc = dna_functions(e, &ans);
    return (void *)(intptr_t)rc;
}

int main(void) {
    assert(dna_version() == 1u);

    /* Strict UTF-8 <-> UTF-16 */
    dna_char u16[32]; size_t len = 0;
    assert(dna_from_utf8("hello", u16, 32, &len) == DNA_OK && len == 5);
    char u8[32];
    assert(dna_to_utf8(u16, len, u8, 32, &len) == DNA_OK && strcmp(u8, "hello") == 0);
    assert(dna_from_utf8("\xFF\xFE", u16, 32, &len) == DNA_REFUSED);

    /* NULL -> DNA_BAD_ARGUMENT (never trap!) */
    assert(dna_engine_new(NULL, NULL) == DNA_BAD_ARGUMENT);

    dna_settings st; memset(&st, 0, sizeof(st));
    st.size = sizeof(st);
    st.processor = DNA_PROCESSOR_AMD;
    dna_engine *e = NULL;
    assert(dna_engine_new(&st, &e) == DNA_OK);
    assert(dna_processor(e) == DNA_PROCESSOR_AMD);

    /* Layer 1: dna_call */
    dna_char fn_sum[8]; dna_from_utf8("SUM", fn_sum, 8, NULL);
    dna_value sargs[2] = { dna_number(10.0), dna_number(32.5) };
    const dna_table *ans = NULL;
    assert(dna_call(e, fn_sum, sargs, 2, &ans) == DNA_OK);
    assert(ans->rows == 1 && ans->columns == 1 && ans->cells[0].kind == DNA_NUMBER);
    assert(fabs(ans->cells[0].as.number - 42.5) < 1e-12);
    dna_free(ans);

    /* dna_functions */
    assert(dna_functions(e, &ans) == DNA_OK && ans->rows >= 100 && ans->columns == 7);
    printf("dna_functions count: %u\n", ans->rows);
    dna_free(ans);

    /* Layer 2: formula value, shown, steps, part, reads */
    dna_char ftxt[64]; dna_from_utf8("=IF(A1>0, A1+A2, 1/0)", ftxt, 64, NULL);
    dna_char a1[8], a2[8], fmt[16];
    dna_from_utf8("A1", a1, 8, NULL);
    dna_from_utf8("A2", a2, 8, NULL);
    dna_from_utf8("0.00", fmt, 16, NULL);
    dna_formula *f = NULL;
    assert(dna_formula_new(e, ftxt, &f) == DNA_OK);
    dna_value v1 = dna_number(5.0), v2 = dna_number(7.0);
    assert(dna_formula_set(f, a1, &v1, 1) == DNA_OK);
    assert(dna_formula_set(f, a2, &v2, 1) == DNA_OK);
    assert(dna_formula_value(f, &ans) == DNA_OK);
    assert(ans->cells[0].kind == DNA_NUMBER && ans->cells[0].as.number == 12.0);
    dna_free(ans);
    assert(dna_formula_shown(f, fmt, &ans) == DNA_OK && ans->cells[0].kind == DNA_TEXT);
    dna_to_utf8(ans->cells[0].as.text, ans->cells[0].length, u8, 32, NULL);
    assert(strcmp(u8, "12.00") == 0);
    dna_free(ans);
    assert(dna_formula_steps(f, &ans) == DNA_OK && ans->rows >= 4);
    dna_free(ans);
    assert(dna_formula_part(f, 10, 5, &ans) == DNA_OK && ans->cells[0].as.number == 12.0);
    dna_free(ans);
    assert(dna_formula_reads(f, &ans) == DNA_OK && ans->rows == 2);
    dna_free(ans);
    dna_formula_free(f);

    /* Editor helpers */
    dna_char pref[16]; dna_from_utf8("=XLO", pref, 16, NULL);
    assert(dna_complete(e, pref, 4, &ans) == DNA_OK && ans->rows >= 1);
    dna_free(ans);
    dna_char calltxt[32]; dna_from_utf8("=SUM(A1, A2", calltxt, 32, NULL);
    assert(dna_call_at(e, calltxt, 10, &ans) == DNA_OK && ans->rows == 1);
    dna_free(ans);
    assert(dna_highlight(e, ftxt, &ans) == DNA_OK && ans->rows >= 6);
    dna_free(ans);

    /* UDF */
    dna_char ufn[16]; dna_from_utf8("TRIPLE", ufn, 16, NULL);
    assert(dna_define(e, ufn, udf_triple, NULL) == DNA_OK);
    dna_value uarg = dna_number(14.0);
    assert(dna_call(e, ufn, &uarg, 1, &ans) == DNA_OK && ans->cells[0].as.number == 42.0);
    dna_free(ans);

    /* Cross-thread owner enforcement -> DNA_WRONG_THREAD */
    pthread_t th; void *res = NULL;
    assert(pthread_create(&th, NULL, wrong_thread_fn, e) == 0);
    pthread_join(th, &res);
    assert((int)(intptr_t)res == DNA_WRONG_THREAD);

    dna_engine_free(e);
    printf("c_abi_smoke: ALL PASSED\n");
    return 0;
}
