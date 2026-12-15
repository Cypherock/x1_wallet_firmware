/**
 * @file    zcash_sinsemilla.c
 * @author  Cypherock X1 Team
 * @brief   Sinsemilla note commitment for Zcash Orchard notes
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

#include "zcash_sinsemilla.h"

#include "mini-gmp.h"
#include "zcash_pallas_constants.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define SIZE_HEX 16
// Sinsemilla processes the message in chunks of K = 10 bits
#define ZCASH_SINSEMILLA_K 10
#define ZCASH_SINSEMILLA_S_DOMAIN "z.cash:SinsemillaS"
// g_d (256) || pk_d (256) || v (64) || rho (255) || psi (255)
#define ZCASH_NOTE_COMMIT_BITS (256 + 256 + 64 + 255 + 255)
#define ZCASH_NOTE_COMMIT_CHUNKS                                               \
  ((ZCASH_NOTE_COMMIT_BITS + ZCASH_SINSEMILLA_K - 1) / ZCASH_SINSEMILLA_K)

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

typedef struct {
  const uint8_t *g_d;
  const uint8_t *pk_d;
  uint8_t value[8];
  const uint8_t *rho;
  const uint8_t *psi;
} note_commit_msg_t;

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Returns the bit at index (little-endian bit order) of the note
 * commitment message; bits past the message are the zero padding.
 */
static uint32_t msg_bit(const note_commit_msg_t *msg, uint32_t index);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static uint32_t msg_bit(const note_commit_msg_t *msg, uint32_t index) {
  const uint8_t *bytes = NULL;
  if (256 > index) {
    bytes = msg->g_d;
  } else if (512 > index) {
    bytes = msg->pk_d;
    index -= 256;
  } else if (576 > index) {
    bytes = msg->value;
    index -= 512;
  } else if (831 > index) {
    bytes = msg->rho;
    index -= 576;
  } else if (ZCASH_NOTE_COMMIT_BITS > index) {
    bytes = msg->psi;
    index -= 831;
  } else {
    return 0;
  }
  return (bytes[index / 8] >> (index % 8)) & 1;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool zcash_sinsemilla_note_commit(const uint8_t *g_d,
                                  const uint8_t *pk_d,
                                  uint64_t value,
                                  const uint8_t *rho,
                                  const uint8_t *psi,
                                  const mpz_t rcm,
                                  uint8_t *cmx) {
  note_commit_msg_t msg = {.g_d = g_d, .pk_d = pk_d, .rho = rho, .psi = psi};
  for (int i = 0; i < 8; i++) {
    msg.value[i] = (uint8_t)(value >> (8 * i));
  }

  zcash_pallas_jacobian_t acc, sum, s;
  mpz_curve_point point, blind;
  mpz_curve_point_init(&point);
  mpz_curve_point_init(&blind);
  // Q = GroupHash_P("z.cash:SinsemillaQ", "z.cash:Orchard-NoteCommit-M") and
  // R = GroupHash_P("z.cash:Orchard-NoteCommit-r", ""): Zcash Protocol Spec
  // v2026.9.1 [NU7], sections 5.4.1.9 (p.88) and 5.4.8.4 (p.105).
  // Gap: the spec does not print Q and R. Their values are generated with
  // pasta_curves 0.6 and checked by the cmx vector in zcash_note_tests.c.
  mpz_set_str(point.x, ZCASH_NOTE_COMMIT_Q_X, SIZE_HEX);
  mpz_set_str(point.y, ZCASH_NOTE_COMMIT_Q_Y, SIZE_HEX);
  zcash_pallas_point_to_jacobian(&point, &acc);

  // acc = (acc + S[chunk]) + acc for every 10-bit chunk
  bool status = true;
  for (uint32_t chunk = 0; status && chunk < ZCASH_NOTE_COMMIT_CHUNKS;
       chunk++) {
    uint32_t index = 0;
    for (uint32_t bit = 0; bit < ZCASH_SINSEMILLA_K; bit++) {
      index |= msg_bit(&msg, chunk * ZCASH_SINSEMILLA_K + bit) << bit;
    }
    uint8_t index_le[4] = {
        index & 0xFF, (index >> 8) & 0xFF, (index >> 16) & 0xFF, index >> 24};
    zcash_pallas_hash_to_jacobian(
        ZCASH_SINSEMILLA_S_DOMAIN, index_le, sizeof(index_le), &s);

    sum = acc;
    status = zcash_pallas_incomplete_add(&s, &sum) &&
             zcash_pallas_incomplete_add(&sum, &acc);
  }

  if (status) {
    // cm = acc + [rcm] R
    mpz_set_str(point.x, ZCASH_NOTE_COMMIT_R_X, SIZE_HEX);
    mpz_set_str(point.y, ZCASH_NOTE_COMMIT_R_Y, SIZE_HEX);
    zcash_pallas_point_multiply(rcm, &point, &blind);
    zcash_pallas_jacobian_to_point(&acc, &point);
    zcash_pallas_point_add(&blind, &point);
    status = !mpz_curve_point_is_infinity(&point);
  }
  if (status) {
    zcash_pallas_fe_to_bytes(point.x, cmx);
  }

  mpz_curve_point_clear(&point);
  mpz_curve_point_clear(&blind);
  return status;
}
