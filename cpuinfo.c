/* cpuinfo.c - Step 1: DETECT
 * Uses the CPUID instruction to ask the processor what it is and what it supports.
 */
#include <cpuid.h>
#include <stdio.h>
#include <string.h>

static void print_feature(const char *name, unsigned int reg, int bit)
{
    printf("  %-11s %s\n", name, (reg >> bit) & 1u ? "yes" : "no");
}

int main(void)
{
    unsigned int a, b, c, d;

    /* Leaf 0: vendor name, stored in EBX, EDX, ECX (in that order) */
    char vendor[13] = {0};
    if (!__get_cpuid(0, &a, &b, &c, &d)) {
        fprintf(stderr, "CPUID is not available\n");
        return 1;
    }
    memcpy(vendor, &b, 4);
    memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4);
    printf("Vendor:   %s\n", vendor);

    /* Leaves 0x80000002-4: model name, 16 characters from each leaf */
    char brand[49] = {0};
    for (unsigned int i = 0; i < 3; i++) {
        if (__get_cpuid(0x80000002u + i, &a, &b, &c, &d)) {
            memcpy(brand + i * 16, &a, 4);
            memcpy(brand + i * 16 + 4, &b, 4);
            memcpy(brand + i * 16 + 8, &c, 4);
            memcpy(brand + i * 16 + 12, &d, 4);
        }
    }
    printf("Model:    %s\n", brand);

    /* Leaf 1: family / model / stepping, plus basic feature bits */
    __get_cpuid(1, &a, &b, &c, &d);
    unsigned int stepping = a & 0xF;
    unsigned int model = (a >> 4) & 0xF;
    unsigned int family = (a >> 8) & 0xF;
    unsigned int base_family = family;
    if (base_family == 0xF)
        family += (a >> 20) & 0xFF;
    if (base_family == 0x6 || base_family == 0xF)
        model += ((a >> 16) & 0xF) << 4;
    printf("Family:   %u  Model: %u  Stepping: %u\n", family, model, stepping);

    printf("Features:\n");
    print_feature("SSE2", d, 26);
    print_feature("SSE4.2", c, 20);
    print_feature("POPCNT", c, 23);
    print_feature("FMA", c, 12);
    print_feature("AVX", c, 28);
    print_feature("Hypervisor", c, 31); /* "yes" means we are inside a VM, e.g. WSL */

    /* Leaf 7, subleaf 0: newer features. AVX2 is bit 5 of EBX */
    if (__get_cpuid_count(7, 0, &a, &b, &c, &d))
        print_feature("AVX2", b, 5);

    return 0;
}
