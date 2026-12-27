/* tests.c - Step 2: TEST
 *
 * Idea behind every test:
 *   1. make random inputs from a seed
 *   2. get the answer from the CPU instruction being tested
 *   3. get the same answer a different way (the "reference")
 *   4. if they differ, report exactly what failed
 *
 * Usage: ./tests <int|fp|asm|avx2|mem> [--seed N] [--iters N] [--core N] [--inject N]
 * Exit code: 0 = PASS, 1 = FAIL, 2 = SKIP, 3 = usage or setup error
 */
#define _GNU_SOURCE
#include <errno.h>
#include <immintrin.h>
#include <inttypes.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PASS = 0, FAIL = 1, SKIP = 2, ERROR = 3 };

void asm_add128(uint64_t a_lo, uint64_t a_hi, uint64_t b_lo, uint64_t b_hi, uint64_t out[2]);
void asm_mul128(uint64_t a, uint64_t b, uint64_t out[2]);

/* ---------- Random numbers (SplitMix64): same seed -> same sequence ---------- */
static uint64_t rng_state;

static uint64_t rnd(void)
{
    uint64_t z = (rng_state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

/* ---------- Fake error: flips ONE bit of the CPU's result ---------- */
static int64_t inject_at = -1; /* -1 means "off" */

static uint64_t maybe_inject(uint64_t result, uint64_t iter)
{
    if (inject_at >= 0 && iter == (uint64_t)inject_at)
        return result ^ (1ull << 7);
    return result;
}

/* ---------- Failure report ---------- */
static int check(const char *op, uint64_t iter, uint64_t in1, uint64_t in2,
                 uint64_t expected, uint64_t got)
{
    if (expected == got)
        return PASS;
    printf("FAIL op=%s iter=%" PRIu64 " in1=0x%016" PRIx64 " in2=0x%016" PRIx64
           " expected=0x%016" PRIx64 " got=0x%016" PRIx64 " diff=0x%016" PRIx64 "\n",
           op, iter, in1, in2, expected, got, expected ^ got);
    return FAIL;
}

/* ---------- References: slow, simple, and they avoid the unit being tested ---------- */

/* Multiply using only shifts and adds, like long multiplication in binary */
static void ref_mul128(uint64_t a, uint64_t b, uint64_t *lo, uint64_t *hi)
{
    uint64_t rlo = 0, rhi = 0, alo = a, ahi = 0;
    while (b) {
        if (b & 1) {
            uint64_t old = rlo;
            rlo += alo;
            rhi += ahi + (rlo < old); /* sum got smaller -> it overflowed -> carry */
        }
        ahi = (ahi << 1) | (alo >> 63);
        alo <<= 1;
        b >>= 1;
    }
    *lo = rlo;
    *hi = rhi;
}

/* Divide using only shifts and subtraction, like long division in binary */
static void ref_div(uint64_t n, uint64_t d, uint64_t *q, uint64_t *r)
{
    uint64_t quot = 0, rem = 0;
    for (int i = 63; i >= 0; i--) {
        uint64_t top = rem >> 63;
        rem = (rem << 1) | ((n >> i) & 1);
        if (top || rem >= d) {
            rem -= d;
            quot |= 1ull << i;
        }
    }
    *q = quot;
    *r = rem;
}

/* ---------- Test 1: integer multiply and divide ---------- */
static int test_int(uint64_t iters)
{
    for (uint64_t i = 0; i < iters; i++) {
        /* volatile stops the compiler working the answer out by itself */
        volatile uint64_t a = rnd();
        volatile uint64_t b = (rnd() >> (rnd() % 64)) | 1; /* varied size, never zero */
        uint64_t lo, hi, q, r;

        ref_mul128(a, b, &lo, &hi);
        if (check("imul", i, a, b, lo, maybe_inject(a * b, i)))
            return FAIL;

        ref_div(a, b, &q, &r);
        if (check("div", i, a, b, q, a / b) || check("mod", i, a, b, r, a % b))
            return FAIL;
    }
    return PASS;
}

/* ---------- Test 2: floating point ----------
 * Whole numbers this small are stored exactly in a double, so there is no rounding
 * and the answer must match integer arithmetic perfectly. */
static int test_fp(uint64_t iters)
{
    for (uint64_t i = 0; i < iters; i++) {
        uint64_t x = rnd() >> 38; /* below 2^26, so x*y stays below 2^52 */
        uint64_t y = (rnd() >> 38) | 1;
        volatile double a = (double)x, b = (double)y;
        volatile double product = a * b;

        if (check("fadd", i, x, y, x + y, (uint64_t)(a + b)) ||
            check("fmul", i, x, y, x * y, maybe_inject((uint64_t)product, i)) ||
            check("fdiv", i, x, y, x, (uint64_t)(product / b)))
            return FAIL;
    }
    return PASS;
}

/* ---------- Test 3: hand-written assembly (see asm_ops.S) ---------- */
static int test_asm(uint64_t iters)
{
    for (uint64_t i = 0; i < iters; i++) {
        uint64_t a = rnd(), b = rnd(), c = rnd(), d = rnd();
        uint64_t out[2], lo, hi;

        /* Every 4th round, force the low half to overflow so the carry is always tested */
        if (i % 4 == 0) {
            a = UINT64_MAX;
            c |= 1;
        }
        asm_add128(a, b, c, d, out);
        lo = a + c;
        hi = b + d + (lo < a);
        if (check("add128_lo", i, a, c, lo, out[0]) || check("adc128_hi", i, b, d, hi, out[1]))
            return FAIL;

        asm_mul128(a, b, out);
        ref_mul128(a, b, &lo, &hi);
        if (check("mul128_lo", i, a, b, lo, maybe_inject(out[0], i)) ||
            check("mul128_hi", i, a, b, hi, out[1]))
            return FAIL;
    }
    return PASS;
}

/* ---------- Test 4: AVX2 (8 numbers at once) against one at a time ---------- */
__attribute__((target("avx2"))) static int test_avx2(uint64_t iters)
{
    for (uint64_t i = 0; i < iters; i++) {
        uint32_t a[8], b[8], sum[8], prod[8];
        for (int k = 0; k < 8; k++) {
            a[k] = (uint32_t)rnd();
            b[k] = (uint32_t)rnd();
        }
        __m256i va = _mm256_loadu_si256((const __m256i *)a);
        __m256i vb = _mm256_loadu_si256((const __m256i *)b);
        _mm256_storeu_si256((__m256i *)sum, _mm256_add_epi32(va, vb));
        _mm256_storeu_si256((__m256i *)prod, _mm256_mullo_epi32(va, vb));

        for (int k = 0; k < 8; k++) {
            uint64_t p = k == 0 ? maybe_inject(prod[k], i) : prod[k];
            if (check("vpaddd", i, a[k], b[k], (uint32_t)(a[k] + b[k]), sum[k]) ||
                check("vpmulld", i, a[k], b[k], (uint32_t)(a[k] * b[k]), p))
                return FAIL;
        }
    }
    return PASS;
}

/* ---------- Test 5: memory ----------
 * Fill 32 MB (larger than the i5-4590's 6 MB L3 cache) with a pattern, read it back,
 * then repeat with every bit flipped so each bit is tested as both 0 and 1. */
static int test_mem(uint64_t passes)
{
    const size_t n = 32u * 1024 * 1024 / sizeof(uint64_t);
    uint64_t *raw = malloc(n * sizeof *raw);
    if (!raw) {
        fprintf(stderr, "out of memory\n");
        return ERROR;
    }
    volatile uint64_t *buf = raw;
    int result = PASS;

    for (uint64_t p = 0; p < passes && result == PASS; p++) {
        uint64_t key = rnd();
        for (int flip = 0; flip < 2 && result == PASS; flip++) {
            uint64_t mask = flip ? ~key : key;
            for (size_t i = 0; i < n; i++)
                buf[i] = (i * 0x9E3779B97F4A7C15ull) ^ mask;
            for (size_t i = 0; i < n && result == PASS; i++) {
                uint64_t got = buf[i];
                if (i == 0 && flip == 0)
                    got = maybe_inject(got, p);
                result = check("mem", p, i, mask, (i * 0x9E3779B97F4A7C15ull) ^ mask, got);
            }
        }
    }
    free(raw);
    return result;
}

/* ---------- Main ---------- */
static const struct {
    const char *name;
    int (*run)(uint64_t);
    uint64_t default_iters;
} TESTS[] = {
    {"int", test_int, 200000},
    {"fp", test_fp, 5000000},
    {"asm", test_asm, 500000},
    {"avx2", test_avx2, 1000000},
    {"mem", test_mem, 4},
};
#define NTESTS (sizeof TESTS / sizeof TESTS[0])

static int usage(void)
{
    fprintf(stderr, "usage: ./tests <int|fp|asm|avx2|mem> "
                    "[--seed N] [--iters N] [--core N] [--inject N]\n");
    return ERROR;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc % 2 != 0) /* program + test name + pairs of "--option value" */
        return usage();

    size_t t = 0;
    while (t < NTESTS && strcmp(argv[1], TESTS[t].name) != 0)
        t++;
    if (t == NTESTS)
        return usage();

    uint64_t seed = 1, iters = TESTS[t].default_iters;
    int core = -1;

    for (int i = 2; i < argc; i += 2) {
        char *end;
        errno = 0;
        uint64_t v = strtoull(argv[i + 1], &end, 0);
        if (errno || *end || end == argv[i + 1] || argv[i + 1][0] == '-')
            return usage();
        if (!strcmp(argv[i], "--seed"))
            seed = v;
        else if (!strcmp(argv[i], "--iters") && v > 0)
            iters = v;
        else if (!strcmp(argv[i], "--core") && v < CPU_SETSIZE)
            core = (int)v;
        else if (!strcmp(argv[i], "--inject") && v <= INT64_MAX)
            inject_at = (int64_t)v;
        else
            return usage();
    }
    if (inject_at >= 0 && (uint64_t)inject_at >= iters) {
        fprintf(stderr, "--inject must be smaller than --iters (%" PRIu64 ")\n", iters);
        return ERROR;
    }

    if (core >= 0) { /* pin this program to one core */
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(core, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0) {
            perror("sched_setaffinity");
            return ERROR;
        }
    }

    if (!strcmp(TESTS[t].name, "avx2") && !__builtin_cpu_supports("avx2")) {
        printf("SKIP test=avx2 reason=not_supported\n");
        return SKIP;
    }

    rng_state = seed;
    int result = TESTS[t].run(iters);
    if (result != ERROR)
        printf("%s test=%s seed=%" PRIu64 " iters=%" PRIu64 " core=%d\n",
               result == PASS ? "PASS" : "FAILED", TESTS[t].name, seed, iters, core);
    return result;
}
