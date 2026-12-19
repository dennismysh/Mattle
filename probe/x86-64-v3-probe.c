// Checks that this x86-64 environment really executes the x86-64-v3
// instructions that Rattle's compiler and the programs it builds rely on.
//
// It runs one instruction from each feature and catches SIGILL, so an
// emulator (Rosetta, QEMU) that advertises a feature but can't execute it,
// or executes it wrongly, is caught too. Build: cc -O1 -static -o probe x86-64-v3-probe.c
// Exit status: 0 if every feature works, 1 otherwise.

#include <cpuid.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static sigjmp_buf jump;

static void on_sigill(int signal) {
    (void)signal;
    siglongjmp(jump, 1);
}

// Each test returns 1 if the instruction gave the right answer.

static int test_sse42(void) {
    // Compare CRC32 (the Castagnoli polynomial) of one byte with a software version.
    uint32_t crc = 0, expected = 0x61;
    for (int bit = 0; bit < 8; bit++)
        expected = (expected >> 1) ^ (0x82f63b78u & -(expected & 1));
    __asm__ volatile("crc32b %1, %0" : "+r"(crc) : "r"((uint8_t)0x61));
    return crc == expected;
}

static int test_popcnt(void) {
    uint64_t x = 0xf0f0, n;
    __asm__ volatile("popcnt %1, %0" : "=r"(n) : "r"(x));
    return n == 8;
}

static int test_lzcnt(void) {
    // Without LZCNT this decodes as BSR, which gives 0 here rather than 31.
    uint32_t x = 1, n;
    __asm__ volatile("lzcnt %1, %0" : "=r"(n) : "r"(x));
    return n == 31;
}

static int test_bmi1(void) {
    uint64_t a = 0xff00, b = 0x0ff0, r;
    __asm__ volatile("andn %2, %1, %0" : "=r"(r) : "r"(a), "r"(b));
    return r == 0x00f0;  // ~a & b
}

static int test_bmi2(void) {
    uint64_t source = 0xff, mask = 0xf0f0, r;
    __asm__ volatile("pdep %2, %1, %0" : "=r"(r) : "r"(source), "r"(mask));
    return r == 0xf0f0;
}

static int test_movbe(void) {
    uint32_t in = 0x11223344, out;
    __asm__ volatile("movbe %1, %0" : "=r"(out) : "m"(in));
    return out == 0x44332211;
}

static int test_avx2(void) {
    int32_t a[8] = {1, 2, 3, 4, 5, 6, 7, 8}, r[8];
    __asm__ volatile(
        "vmovdqu %1, %%ymm0\n\t"
        "vpaddd %%ymm0, %%ymm0, %%ymm1\n\t"
        "vmovdqu %%ymm1, %0\n\t"
        "vzeroupper"
        : "=m"(r) : "m"(a) : "xmm0", "xmm1");
    for (int i = 0; i < 8; i++)
        if (r[i] != 2 * a[i]) return 0;
    return 1;
}

static int test_fma(void) {
    float a[8], b[8], c[8], r[8];
    for (int i = 0; i < 8; i++) a[i] = (float)i, b[i] = 2.0f, c[i] = 1.0f;
    __asm__ volatile(
        "vmovups %1, %%ymm0\n\t"
        "vmovups %2, %%ymm1\n\t"
        "vmovups %3, %%ymm2\n\t"
        "vfmadd231ps %%ymm1, %%ymm0, %%ymm2\n\t"  // ymm2 += ymm0 * ymm1
        "vmovups %%ymm2, %0\n\t"
        "vzeroupper"
        : "=m"(r) : "m"(a), "m"(b), "m"(c) : "xmm0", "xmm1", "xmm2");
    for (int i = 0; i < 8; i++)
        if (r[i] != 2.0f * (float)i + 1.0f) return 0;
    return 1;
}

static int test_f16c(void) {
    uint16_t half[8] = {0x3c00, 0x4000, 0, 0, 0, 0, 0, 0};  // 1.0, 2.0
    float r[8];
    __asm__ volatile(
        "vcvtph2ps %1, %%ymm0\n\t"
        "vmovups %%ymm0, %0\n\t"
        "vzeroupper"
        : "=m"(r) : "m"(half) : "xmm0");
    return r[0] == 1.0f && r[1] == 2.0f;
}

struct feature {
    const char *name;
    int (*test)(void);
};

static const struct feature features[] = {
    {"SSE4.2", test_sse42}, {"POPCNT", test_popcnt}, {"LZCNT", test_lzcnt},
    {"BMI1", test_bmi1},    {"BMI2", test_bmi2},     {"MOVBE", test_movbe},
    {"AVX2", test_avx2},    {"FMA", test_fma},       {"F16C", test_f16c},
};

int main(void) {
    unsigned eax, ebx, ecx, edx;
    char vendor[13] = {0};
    if (__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        memcpy(vendor, &ebx, 4), memcpy(vendor + 4, &edx, 4), memcpy(vendor + 8, &ecx, 4);
        printf("CPU vendor as reported: %s\n", vendor);
    }

    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_handler = on_sigill;
    sigemptyset(&action.sa_mask);
    sigaction(SIGILL, &action, NULL);

    int failures = 0;
    for (size_t i = 0; i < sizeof features / sizeof features[0]; i++) {
        const char *verdict;
        if (sigsetjmp(jump, 1)) {
            verdict = "MISSING (illegal instruction)";
            failures++;
        } else if (features[i].test()) {
            verdict = "ok";
        } else {
            verdict = "WRONG RESULT";
            failures++;
        }
        printf("  %-7s %s\n", features[i].name, verdict);
    }

    if (failures) {
        printf("\nThis environment is not x86-64-v3, so Rattle will crash here with SIGILL.\n"
               "On an Apple Silicon Mac this usually means Rosetta is running the container:\n"
               "switch your container runtime to QEMU emulation (see README.md).\n");
        return 1;
    }
    printf("\nThis environment runs x86-64-v3 code, which is what Rattle needs.\n");
    return 0;
}
