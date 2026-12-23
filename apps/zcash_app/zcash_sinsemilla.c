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
#include "mpz_sinsemilla.h"
#include "zcash_note_commit_constants.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define SIZE_HEX 16
// g_d (256) || pk_d (256) || v (64) || rho (255) || psi (255)
#define ZCASH_NOTE_COMMIT_BITS (256 + 256 + 64 + 255 + 255)
#define ZCASH_NOTE_COMMIT_BYTES ((ZCASH_NOTE_COMMIT_BITS + 7) / 8)

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Appends the first n_bits of in (little-endian bit order) to the
 * message at the bit offset, and advances the offset.
 */
static void append_bits(uint8_t *msg,
                        size_t *offset,
                        const uint8_t *in,
                        size_t n_bits);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void append_bits(uint8_t *msg,
                        size_t *offset,
                        const uint8_t *in,
                        size_t n_bits) {
  for (size_t i = 0; i < n_bits; i++, (*offset)++) {
    uint8_t bit = (in[i / 8] >> (i % 8)) & 1;
    msg[*offset / 8] |= bit << (*offset % 8);
  }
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
  // NoteCommit^Orchard = SinsemillaCommit("z.cash:Orchard-NoteCommit",
  // g_d || pk_d || I2LEBSP_64(v) || rho || psi): Zcash Protocol Spec v2026.9.1
  // [NU7], section 5.4.8.4 "Sinsemilla commitments", p.105
  uint8_t value_le[8] = {0};
  for (int i = 0; i < 8; i++) {
    value_le[i] = (uint8_t)(value >> (8 * i));
  }
  uint8_t msg[ZCASH_NOTE_COMMIT_BYTES] = {0};
  size_t offset = 0;
  append_bits(msg, &offset, g_d, 256);
  append_bits(msg, &offset, pk_d, 256);
  append_bits(msg, &offset, value_le, 64);
  append_bits(msg, &offset, rho, 255);
  append_bits(msg, &offset, psi, 255);

  mpz_curve_point q, r, cm;
  mpz_curve_point_init(&q);
  mpz_curve_point_init(&r);
  mpz_curve_point_init(&cm);
  // Q = GroupHash_P("z.cash:SinsemillaQ", "z.cash:Orchard-NoteCommit-M") and
  // R = GroupHash_P("z.cash:Orchard-NoteCommit-r", ""): Zcash Protocol Spec
  // v2026.9.1 [NU7], sections 5.4.1.9 (p.88) and 5.4.8.4 (p.105).
  // Gap: the spec does not print Q and R. Their values are generated with
  // pasta_curves 0.6 and checked by the cmx vector in zcash_note_tests.c.
  mpz_set_str(q.x, ZCASH_NOTE_COMMIT_Q_X, SIZE_HEX);
  mpz_set_str(q.y, ZCASH_NOTE_COMMIT_Q_Y, SIZE_HEX);
  mpz_set_str(r.x, ZCASH_NOTE_COMMIT_R_X, SIZE_HEX);
  mpz_set_str(r.y, ZCASH_NOTE_COMMIT_R_Y, SIZE_HEX);

  bool status =
      sinsemilla_commit(&q, &r, rcm, msg, ZCASH_NOTE_COMMIT_BITS, &cm) &&
      !mpz_curve_point_is_infinity(&cm);
  if (status) {
    // cmx = Extract_P(cm): section 5.4.9.7 "Coordinate Extractor for Pallas",
    // p.113
    pallas_fe_to_bytes(cm.x, cmx);
  }

  mpz_curve_point_clear(&q);
  mpz_curve_point_clear(&r);
  mpz_curve_point_clear(&cm);
  return status;
}
