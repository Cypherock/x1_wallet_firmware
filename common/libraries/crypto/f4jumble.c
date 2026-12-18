/**
 * @file    f4jumble.c
 * @author  Cypherock X1 Team
 * @brief   F4Jumble^-1 of ZIP 316 (Zcash unified addresses)
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2025 by HODL TECH PTE LTD
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject
 * to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR
 * ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 *
 * "Commons Clause" License Condition v1.0
 *
 * The Software is provided to you by the Licensor under the License,
 * as defined below, subject to the following condition.
 *
 * Without limiting other conditions in the License, the grant of
 * rights under the License will not include, and the License does not
 * grant to you, the right to Sell the Software.
 *
 * For purposes of the foregoing, "Sell" means practicing any or all
 * of the rights granted to you under the License to provide to third
 * parties, for a fee or other consideration (including without
 * limitation fees for hosting or consulting/ support services related
 * to the Software), a product or service whose value derives, entirely
 * or substantially, from the functionality of the Software. Any license
 * notice or attribution required by the License must also include
 * this Commons Clause License Condition notice.
 *
 * Software: All X1Wallet associated files.
 * License: MIT
 * Licensor: HODL TECH PTE LTD
 *
 ******************************************************************************
 */

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include "f4jumble.h"

#include "blake2b.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define F4JUMBLE_HASH_SIZE 64
#define F4JUMBLE_PERSONAL_SIZE 16

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief F4Jumble G round: right ^= G_i(left), in 64-byte blocks.
 */
static void g_round(uint8_t i,
                    const uint8_t *left,
                    size_t left_len,
                    uint8_t *right,
                    size_t right_len);

/**
 * @brief F4Jumble H round: left ^= H_i(right), truncated to left_len.
 */
static void h_round(uint8_t i,
                    uint8_t *left,
                    size_t left_len,
                    const uint8_t *right,
                    size_t right_len);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void g_round(uint8_t i,
                    const uint8_t *left,
                    size_t left_len,
                    uint8_t *right,
                    size_t right_len) {
  // G_i(u) = the first l_R bytes of BLAKE2b-512("UA_F4Jumble_G" || i ||
  // I2LEOSP_16(j), u) for j = 0, 1, ...: ZIP 316 section #jumbling
  uint8_t personal[F4JUMBLE_PERSONAL_SIZE] = "UA_F4Jumble_G";
  uint8_t mask[F4JUMBLE_HASH_SIZE] = {0};

  personal[13] = i;
  for (size_t j = 0; j * F4JUMBLE_HASH_SIZE < right_len; j++) {
    personal[14] = j & 0xFF;
    personal[15] = (j >> 8) & 0xFF;
    blake2b_Personal(
        left, left_len, personal, sizeof(personal), mask, sizeof(mask));
    for (size_t k = 0;
         k < F4JUMBLE_HASH_SIZE && j * F4JUMBLE_HASH_SIZE + k < right_len;
         k++) {
      right[j * F4JUMBLE_HASH_SIZE + k] ^= mask[k];
    }
  }
}

static void h_round(uint8_t i,
                    uint8_t *left,
                    size_t left_len,
                    const uint8_t *right,
                    size_t right_len) {
  // H_i(u) = BLAKE2b-(8 l_L)("UA_F4Jumble_H" || i || 0 || 0, u): ZIP 316
  // section #jumbling
  uint8_t personal[F4JUMBLE_PERSONAL_SIZE] = "UA_F4Jumble_H";
  uint8_t mask[F4JUMBLE_HASH_SIZE] = {0};

  personal[13] = i;
  blake2b_Personal(
      right, right_len, personal, sizeof(personal), mask, left_len);
  for (size_t k = 0; k < left_len; k++) {
    left[k] ^= mask[k];
  }
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool f4jumble_inv(uint8_t *msg, size_t len) {
  // F4Jumble^-1: ZIP 316 section #jumbling
  if (NULL == msg || F4JUMBLE_MIN_LENGTH > len || F4JUMBLE_MAX_LENGTH < len) {
    return false;
  }

  // l_L = min(l_H, floor(l_M / 2)), l_R = l_M - l_L
  size_t left_len = len / 2;
  if (F4JUMBLE_HASH_SIZE < left_len) {
    left_len = F4JUMBLE_HASH_SIZE;
  }
  uint8_t *left = msg;
  uint8_t *right = msg + left_len;
  size_t right_len = len - left_len;
  // the rounds of F4Jumble in reverse order
  h_round(1, left, left_len, right, right_len);
  g_round(1, left, left_len, right, right_len);
  h_round(0, left, left_len, right, right_len);
  g_round(0, left, left_len, right, right_len);
  return true;
}
