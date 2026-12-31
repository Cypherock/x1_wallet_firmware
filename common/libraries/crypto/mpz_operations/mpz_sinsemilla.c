/**
 * @file    mpz_sinsemilla.c
 * @author  Cypherock X1 Team
 * @brief   Sinsemilla hash and commitment on the Pallas curve (Zcash Orchard)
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

#include "mpz_sinsemilla.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

// Sinsemilla processes the message in chunks of K = 10 bits
#define SINSEMILLA_K 10
#define SINSEMILLA_S_DOMAIN "z.cash:SinsemillaS"

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Returns the bit at index (little-endian bit order) of the message;
 * bits past the message are the zero padding.
 */
static uint32_t msg_bit(const uint8_t *msg, size_t msg_bits, size_t index);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static uint32_t msg_bit(const uint8_t *msg, size_t msg_bits, size_t index) {
  // "pad M to n * k bits by appending zero bits": section 5.4.1.9, p.89
  if (msg_bits <= index) {
    return 0;
  }
  return (msg[index / 8] >> (index % 8)) & 1;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool sinsemilla_hash_to_point(const mpz_curve_point *q,
                              const uint8_t *msg,
                              size_t msg_bits,
                              pallas_jacobian_t *out) {
  // SinsemillaHashToPoint: Zcash Protocol Spec v2026.9.1 [NU7], section
  // 5.4.1.9 "Sinsemilla Hash Function", p.88-89
  pallas_jacobian_t sum, s;
  pallas_point_to_jacobian(q, out);

  // acc = (acc + S[chunk]) + acc for every 10-bit chunk
  bool status = true;
  size_t chunks = (msg_bits + SINSEMILLA_K - 1) / SINSEMILLA_K;
  for (size_t chunk = 0; status && chunk < chunks; chunk++) {
    uint32_t index = 0;
    for (uint32_t bit = 0; bit < SINSEMILLA_K; bit++) {
      index |= msg_bit(msg, msg_bits, chunk * SINSEMILLA_K + bit) << bit;
    }
    // S(j) = GroupHash_P("z.cash:SinsemillaS", I2LEOSP_32(j)), p.88
    uint8_t index_le[4] = {
        index & 0xFF, (index >> 8) & 0xFF, (index >> 16) & 0xFF, index >> 24};
    pallas_hash_to_jacobian(
        SINSEMILLA_S_DOMAIN, index_le, sizeof(index_le), &s);

    sum = *out;
    status =
        pallas_incomplete_add(&s, &sum) && pallas_incomplete_add(&sum, out);
  }
  return status;
}

bool sinsemilla_commit(const mpz_curve_point *q,
                       const mpz_curve_point *r,
                       const mpz_t rcm,
                       const uint8_t *msg,
                       size_t msg_bits,
                       mpz_curve_point *out) {
  // SinsemillaCommit: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.8.4
  // "Sinsemilla commitments", p.105
  pallas_jacobian_t acc;
  mpz_curve_point blind;
  mpz_curve_point_init(&blind);

  bool status = sinsemilla_hash_to_point(q, msg, msg_bits, &acc);
  if (status) {
    // cm = acc + [rcm] R
    pallas_point_multiply(rcm, r, &blind);
    pallas_jacobian_to_point(&acc, out);
    pallas_point_add(&blind, out);
  }

  mpz_curve_point_clear(&blind);
  return status;
}
