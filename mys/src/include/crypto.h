/**
 * @file src/include/crypto.h
 * @brief crypto module for SexyOS.
 */
#ifndef LP_CRYPTO_H
#define LP_CRYPTO_H

#include "lp/types.h"

typedef struct {
    UINT32 state[16];
    UINT8  block[64];
    UINTN  idx;
} EfiCsprng;

void EfiCsprngInit(EfiCsprng *rng);
void EfiCsprngReseed(EfiCsprng *rng);
void EfiCsprngBytes(EfiCsprng *rng, UINT8 *buf, UINTN len);

#endif
