// SPDX-License-Identifier: MIT
// Unit test for libchrome-nosme.so getauxval() SME masking shim.

#define _GNU_SOURCE
#include <asm/hwcap.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <unistd.h>

static unsigned long all_hwcap2_sme_bits(void) {
    unsigned long mask = 0;
#ifdef HWCAP2_SME
    mask |= (unsigned long)HWCAP2_SME;
#endif
#ifdef HWCAP2_SME_I16I64
    mask |= (unsigned long)HWCAP2_SME_I16I64;
#endif
#ifdef HWCAP2_SME_F64F64
    mask |= (unsigned long)HWCAP2_SME_F64F64;
#endif
#ifdef HWCAP2_SME_I8I32
    mask |= (unsigned long)HWCAP2_SME_I8I32;
#endif
#ifdef HWCAP2_SME_F16F32
    mask |= (unsigned long)HWCAP2_SME_F16F32;
#endif
#ifdef HWCAP2_SME_B16F32
    mask |= (unsigned long)HWCAP2_SME_B16F32;
#endif
#ifdef HWCAP2_SME_F32F32
    mask |= (unsigned long)HWCAP2_SME_F32F32;
#endif
#ifdef HWCAP2_SME_FA64
    mask |= (unsigned long)HWCAP2_SME_FA64;
#endif
#ifdef HWCAP2_SME2
    mask |= (unsigned long)HWCAP2_SME2;
#endif
#ifdef HWCAP2_SME2P1
    mask |= (unsigned long)HWCAP2_SME2P1;
#endif
#ifdef HWCAP2_SME_I16I32
    mask |= (unsigned long)HWCAP2_SME_I16I32;
#endif
#ifdef HWCAP2_SME_BI32I32
    mask |= (unsigned long)HWCAP2_SME_BI32I32;
#endif
#ifdef HWCAP2_SME_B16B16
    mask |= (unsigned long)HWCAP2_SME_B16B16;
#endif
#ifdef HWCAP2_SME_F16F16
    mask |= (unsigned long)HWCAP2_SME_F16F16;
#endif
#ifdef HWCAP2_SME_LUTV2
    mask |= (unsigned long)HWCAP2_SME_LUTV2;
#endif
#ifdef HWCAP2_SME_F8F16
    mask |= (unsigned long)HWCAP2_SME_F8F16;
#endif
#ifdef HWCAP2_SME_F8F32
    mask |= (unsigned long)HWCAP2_SME_F8F32;
#endif
#ifdef HWCAP2_SME_SF8FMA
    mask |= (unsigned long)HWCAP2_SME_SF8FMA;
#endif
#ifdef HWCAP2_SME_SF8DP4
    mask |= (unsigned long)HWCAP2_SME_SF8DP4;
#endif
#ifdef HWCAP2_SME_SF8DP2
    mask |= (unsigned long)HWCAP2_SME_SF8DP2;
#endif
    return mask;
}

int main(int argc, char **argv) {
    int expect_masked = 0;
    int expect_raw = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--expect-masked") == 0) {
            expect_masked = 1;
        } else if (strcmp(argv[i], "--expect-raw") == 0) {
            expect_raw = 1;
        } else {
            fprintf(stderr, "Usage: %s [--expect-raw|--expect-masked]\n", argv[0]);
            return 2;
        }
    }

    unsigned long hwcap = getauxval(AT_HWCAP);
    unsigned long hwcap2 = getauxval(AT_HWCAP2);
    unsigned long pagesz = getauxval(AT_PAGESZ);

    errno = 0;
    unsigned long bogus = getauxval(0xdeadbeefUL);
    int bogus_errno = errno;

    printf("AT_HWCAP  = 0x%016lx\n", hwcap);
    printf("AT_HWCAP2 = 0x%016lx\n", hwcap2);
    printf("AT_PAGESZ = %lu\n", pagesz);

    if (pagesz != (unsigned long)sysconf(_SC_PAGESIZE)) {
        fprintf(stderr, "FAIL: AT_PAGESZ mismatch (%lu)\n", pagesz);
        return 1;
    }
    if (bogus != 0 || bogus_errno != ENOENT) {
        fprintf(stderr, "FAIL: unknown auxv type returned %lu (errno=%d, expected 0/ENOENT)\n",
                bogus, bogus_errno);
        return 1;
    }
    if ((hwcap & (unsigned long)HWCAP_FP) == 0 || (hwcap & (unsigned long)HWCAP_ASIMD) == 0) {
        fprintf(stderr, "FAIL: basic AT_HWCAP FP/ASIMD bits missing (0x%lx)\n", hwcap);
        return 1;
    }

    unsigned long sme_mask = all_hwcap2_sme_bits();
    unsigned long non_sme_hwcap2 = hwcap2 & ~sme_mask;

    if (expect_raw) {
        if ((hwcap2 & (unsigned long)HWCAP2_SME) == 0 ||
            (hwcap2 & (unsigned long)HWCAP2_SME2) == 0) {
            fprintf(stderr, "FAIL: raw AT_HWCAP2 missing SME/SME2 (0x%016lx)\n", hwcap2);
            return 1;
        }
        printf("PASS: raw AT_HWCAP2 exposes SME & SME2 (sme_bits=0x%016lx non_sme=0x%016lx)\n",
               hwcap2 & sme_mask, non_sme_hwcap2);
    }

    if (expect_masked) {
        if ((hwcap2 & sme_mask) != 0) {
            fprintf(stderr, "FAIL: masked AT_HWCAP2 still has SME bits set: 0x%016lx\n",
                    hwcap2 & sme_mask);
            return 1;
        }
        if (non_sme_hwcap2 == 0) {
            fprintf(stderr, "FAIL: masked AT_HWCAP2 cleared non-SME bits (got 0)\n");
            return 1;
        }
        printf("PASS: masked AT_HWCAP2 clears all SME bits (remaining=0x%016lx)\n", hwcap2);
    }

    return 0;
}
