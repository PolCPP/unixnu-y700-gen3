/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#pragma once
#include <CommonCrypto/CommonDigest.h>
typedef CC_SHA256_CTX SHA256_CTX;
#define SHA256_Init CC_SHA256_Init
#define SHA256_Update(c, p, n) CC_SHA256_Update(c, p, (CC_LONG)(n))
#define SHA256_Final CC_SHA256_Final
