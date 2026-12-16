/**
 * @file    f4jumble.h
 * @author  Cypherock X1 Team
 * @brief   F4Jumble^-1 of ZIP 316 (Zcash unified addresses)
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef F4JUMBLE_H
#define F4JUMBLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

// l_M bounds of F4Jumble: 38 <= l_M <= l^MAX_M = (2^16 + 1) * l_H
#define F4JUMBLE_MIN_LENGTH 38
#define F4JUMBLE_MAX_LENGTH 4194368

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Reverses F4Jumble in place: M = F4Jumble^-1(M).
 * @details F4Jumble with H = BLAKE2b-(8 l_L) personalized "UA_F4Jumble_H" || i
 * || 0 || 0 and G = BLAKE2b-512 blocks personalized "UA_F4Jumble_G" || i ||
 * I2LEOSP_16(j), l_H = 64, l_L = min(l_H, floor(l_M / 2)) and the inverse
 * rounds in reverse order: https://zips.z.cash/zip-0316 section #jumbling.
 *
 * @param[in,out] msg The jumbled message, replaced by the original
 * @param[in] len The length of the message in bytes, between
 * F4JUMBLE_MIN_LENGTH and F4JUMBLE_MAX_LENGTH
 *
 * @return bool Indicating if the length is valid (msg is unchanged if not)
 */
bool f4jumble_inv(uint8_t *msg, size_t len);

#endif /* F4JUMBLE_H */
