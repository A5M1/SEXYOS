/**
 * @file src/crypto/chacha20.c
 * @brief chacha20 module for SexyOS.
 */
#include "crypto.h"
#include "lp/hal.h"

static inline int CpuRdseed64(UINT64 *out)
{
    UINT8 ok;
    __asm__ volatile ("rdseed %0; setc %1" : "=r"(*out), "=qm"(ok) : : "cc");
    return ok ? 1 : 0;
}

static inline int CpuRdrand64(UINT64 *out)
{
    UINT8 ok;
    __asm__ volatile ("rdrand %0; setc %1" : "=r"(*out), "=qm"(ok) : : "cc");
    return ok ? 1 : 0;
}

static int gRngProbed;
static int gHasRdrand, gHasRdseed;

static void ProbeRng(void)
{
    UINT32 a, b, c, d;
    if (gRngProbed) return;
    gRngProbed = 1;
    cpu_cpuid(1, 0, &a, &b, &c, &d);
    gHasRdrand = (c & (1u << 30)) != 0;
    cpu_cpuid(7, 0, &a, &b, &c, &d);
    gHasRdseed = (b & (1u << 18)) != 0;
}

static UINT64 GetEntropy64(void)
{
    UINT64 val = 0;
    int i;
    ProbeRng();
    if (gHasRdseed)
        for (i = 0; i < 64; ++i)
            if (CpuRdseed64(&val)) return val;
    if (gHasRdrand)
        for (i = 0; i < 64; ++i)
            if (CpuRdrand64(&val)) return val;
    return cpu_rdtsc();
}

static inline UINT32 Rotl32(UINT32 x, int n)
{
    return (x << n) | (x >> (32 - n));
}

static inline void QuarterRound(UINT32 *x, int a, int b, int c, int d)
{
    x[a] += x[b]; x[d] = Rotl32(x[d] ^ x[a], 16);
    x[c] += x[d]; x[b] = Rotl32(x[b] ^ x[c], 12);
    x[a] += x[b]; x[d] = Rotl32(x[d] ^ x[a], 8);
    x[c] += x[d]; x[b] = Rotl32(x[b] ^ x[c], 7);
}

static void ChaCha20Block(const UINT32 state[16], UINT8 out[64])
{
    UINT32 x[16];
    int i;
    for (i = 0; i < 16; ++i) x[i] = state[i];
    for (i = 0; i < 10; ++i) {
        QuarterRound(x, 0, 4, 8, 12);
        QuarterRound(x, 1, 5, 9, 13);
        QuarterRound(x, 2, 6, 10, 14);
        QuarterRound(x, 3, 7, 11, 15);
        QuarterRound(x, 0, 5, 10, 15);
        QuarterRound(x, 1, 6, 11, 12);
        QuarterRound(x, 2, 7, 8, 13);
        QuarterRound(x, 3, 4, 9, 14);
    }
    for (i = 0; i < 16; ++i) {
        UINT32 res = x[i] + state[i];
        out[i * 4 + 0] = (UINT8)(res & 0xffU);
        out[i * 4 + 1] = (UINT8)((res >> 8) & 0xffU);
        out[i * 4 + 2] = (UINT8)((res >> 16) & 0xffU);
        out[i * 4 + 3] = (UINT8)((res >> 24) & 0xffU);
    }
}

void EfiCsprngReseed(EfiCsprng *rng)
{
    static const UINT32 constants[4] = {
        0x61707865U, 0x3320646eU, 0x79622d32U, 0x6b206574U
    };
    UINT8 seed[48];
    int i, b;
    for (i = 0; i < 6; ++i) {
        UINT64 r = GetEntropy64();
        for (b = 0; b < 8; ++b)
            seed[i * 8 + b] = (UINT8)((r >> (b * 8)) & 0xffU);
    }
    for (i = 0; i < 4; ++i) rng->state[i] = constants[i];
    for (i = 0; i < 12; ++i) {
        rng->state[4 + i] =
            ((UINT32)seed[i * 4 + 0]) |
            ((UINT32)seed[i * 4 + 1] << 8) |
            ((UINT32)seed[i * 4 + 2] << 16) |
            ((UINT32)seed[i * 4 + 3] << 24);
    }
    rng->idx = sizeof(rng->block);
}

void EfiCsprngInit(EfiCsprng *rng)
{
    EfiCsprngReseed(rng);
}

void EfiCsprngBytes(EfiCsprng *rng, UINT8 *buf, UINTN len)
{
    UINTN pos = 0;
    while (pos < len) {
        if (rng->idx >= sizeof(rng->block)) {
            if (++rng->state[12] == 0) ++rng->state[13];
            ChaCha20Block(rng->state, rng->block);
            rng->idx = 0;
        }
        buf[pos++] = rng->block[rng->idx++];
    }
}
