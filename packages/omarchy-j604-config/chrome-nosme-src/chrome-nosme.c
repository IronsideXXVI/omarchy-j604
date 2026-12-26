// SPDX-License-Identifier: MIT
// Chrome-only LD_PRELOAD shim for Apple Silicon M4 (T8132 / J604).
//
// Bundled Widevine CDM (libwidevinecdm.so) probes AT_HWCAP2 via getauxval()
// and dispatches into an SME-optimized libyuv routine whose prologue runs
// `cntd` before `smstart sm`. Apple M4 exposes SME/SME2 without non-streaming
// SVE, so `cntd` outside streaming mode traps with SIGILL (ILL_ILLOPC).
//
// Interpose getauxval() and mask all SME/SME2 capability bits while keeping
// SME enabled for the rest of the system.

#define _GNU_SOURCE
#include <asm/hwcap.h>
#include <dlfcn.h>
#include <errno.h>
#include <stddef.h>
#include <sys/auxv.h>

typedef unsigned long (*getauxval_fn)(unsigned long);

static getauxval_fn real_getauxval;

static unsigned long sme_hwcap_mask(void) {
    unsigned long mask = 0;
#ifdef HWCAP_SME2P2
    mask |= (unsigned long)HWCAP_SME2P2;
#endif
#ifdef HWCAP_SME_SBITPERM
    mask |= (unsigned long)HWCAP_SME_SBITPERM;
#endif
#ifdef HWCAP_SME_AES
    mask |= (unsigned long)HWCAP_SME_AES;
#endif
#ifdef HWCAP_SME_SFEXPA
    mask |= (unsigned long)HWCAP_SME_SFEXPA;
#endif
#ifdef HWCAP_SME_STMOP
    mask |= (unsigned long)HWCAP_SME_STMOP;
#endif
#ifdef HWCAP_SME_SMOP4
    mask |= (unsigned long)HWCAP_SME_SMOP4;
#endif
    return mask;
}

static unsigned long sme_hwcap2_mask(void) {
    unsigned long mask = 0;
#ifdef HWCAP2_SME
    mask |= (unsigned long)HWCAP2_SME;
#else
    mask |= (1UL << 23);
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
#else
    mask |= (1UL << 37);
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

#ifdef AT_HWCAP3
static unsigned long sme_hwcap3_mask(void) {
    unsigned long mask = 0;
#ifdef HWCAP3_SME_LUT6
    mask |= (unsigned long)HWCAP3_SME_LUT6;
#endif
#ifdef HWCAP3_SME2P3
    mask |= (unsigned long)HWCAP3_SME2P3;
#endif
    return mask;
}
#endif

static getauxval_fn resolve_getauxval(void) {
    getauxval_fn fn = __atomic_load_n(&real_getauxval, __ATOMIC_ACQUIRE);
    if (fn != NULL) {
        return fn;
    }

    int saved_errno = errno;
    void *sym = dlsym(RTLD_NEXT, "getauxval");
    errno = saved_errno;

    if (sym != NULL) {
        union {
            void *obj;
            getauxval_fn fn;
        } cast = { .obj = sym };
        fn = cast.fn;
        __atomic_store_n(&real_getauxval, fn, __ATOMIC_RELEASE);
    }
    return fn;
}

// Resolve glibc's getauxval eagerly at load time, before Chrome's seccomp
// sandbox engages in zygote/utility/CDM child processes.
__attribute__((constructor))
static void chrome_nosme_init(void) {
    (void)resolve_getauxval();
}

__attribute__((visibility("default")))
unsigned long getauxval(unsigned long type) {
    getauxval_fn fn = resolve_getauxval();
    if (fn == NULL) {
        errno = ENOENT;
        return 0;
    }

    unsigned long val = fn(type);
    switch (type) {
    case AT_HWCAP:
        return val & ~sme_hwcap_mask();
    case AT_HWCAP2:
        return val & ~sme_hwcap2_mask();
#ifdef AT_HWCAP3
    case AT_HWCAP3:
        return val & ~sme_hwcap3_mask();
#endif
    default:
        return val;
    }
}
