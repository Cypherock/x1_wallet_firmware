/**
 * @file    zcash_note.c
 * @author  Cypherock X1 Team
 * @brief   Verification of Zcash Ironwood output notes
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

#include "zcash_note.h"

#include <string.h>

#include "blake2b.h"
#include "memzero.h"
#include "mini-gmp.h"
#include "mpz_pallas.h"
#include "rfc7539.h"
#include "zcash_sinsemilla.h"
#include "zcash_ua.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define ZCASH_DIVERSIFY_HASH_DOMAIN "z.cash:Orchard-gd"
#define ZCASH_PRF_EXPAND_PERSONAL "Zcash_ExpandSeed"
#define ZCASH_ORCHARD_KDF_PERSONAL "Zcash_OrchardKDF"
#define ZCASH_PERSONAL_SIZE 16
// PRF^expand domain separators
#define ZCASH_PRF_ESK 0x04
#define ZCASH_PRF_PSI 0x09
#define ZCASH_PRF_RCM_V3 0x0B
#define ZCASH_NOTE_KEY_SIZE 32
#define ZCASH_NOTE_TAG_SIZE 16
#define ZCASH_NOTE_NONCE_SIZE 12
// note plaintext offsets: lead byte, d, v, rseed
#define ZCASH_NOTE_D_OFFSET 1
#define ZCASH_NOTE_V_OFFSET 12
#define ZCASH_NOTE_RSEED_OFFSET 20

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief PRF^expand_rseed(parts): BLAKE2b-512 of rseed and the parts.
 */
static void prf_expand(const uint8_t *rseed,
                       const uint8_t *const *parts,
                       const size_t *sizes,
                       size_t count,
                       uint8_t *out);

/**
 * @brief Decrypts the note ciphertext with the key agreed from esk and pk_d
 * and compares the plaintext with the declared note.
 */
static bool check_ciphertext(const mpz_t esk,
                             const uint8_t *pk_d,
                             const uint8_t *d,
                             uint64_t value,
                             const uint8_t *rseed,
                             const zcash_ironwood_action_t *action);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void prf_expand(const uint8_t *rseed,
                       const uint8_t *const *parts,
                       const size_t *sizes,
                       size_t count,
                       uint8_t *out) {
  // PRF^expand_rseed(t) = BLAKE2b-512("Zcash_ExpandSeed", rseed || t): Zcash
  // Protocol Spec v2026.9.1 [NU7], section 5.4.2 "Pseudo Random Functions",
  // p.93
  blake2b_state ctx = {0};
  blake2b_InitPersonal(
      &ctx, PALLAS_WIDE_SIZE, ZCASH_PRF_EXPAND_PERSONAL, ZCASH_PERSONAL_SIZE);
  blake2b_Update(&ctx, rseed, ZCASH_RSEED_SIZE);
  for (size_t i = 0; i < count; i++) {
    blake2b_Update(&ctx, parts[i], sizes[i]);
  }
  blake2b_Final(&ctx, out, PALLAS_WIDE_SIZE);
}

static bool check_ciphertext(const mpz_t esk,
                             const uint8_t *pk_d,
                             const uint8_t *d,
                             uint64_t value,
                             const uint8_t *rseed,
                             const zcash_ironwood_action_t *action) {
  // Zcash Protocol Spec v2026.9.1 [NU7], section 4.20.1 "Encryption (Sapling
  // and Orchard)", p.73-74
  uint8_t shared[PALLAS_ENCODING_SIZE] = {0};
  uint8_t key[ZCASH_NOTE_KEY_SIZE] = {0};
  uint8_t tag[ZCASH_NOTE_TAG_SIZE] = {0};
  uint8_t plaintext[ZCASH_NOTE_PLAINTEXT_SIZE] = {0};
  const uint8_t nonce[ZCASH_NOTE_NONCE_SIZE] = {0};
  mpz_curve_point pk_d_point, shared_point;
  mpz_curve_point_init(&pk_d_point);
  mpz_curve_point_init(&shared_point);

  // KDF^Orchard: section 5.4.5.6 "Orchard Key Derivation", p.97
  // shared secret [esk] pk_d, key = BLAKE2b-256(KDF, shared || epk)
  bool status = pallas_point_from_bytes(pk_d, &pk_d_point);
  if (status) {
    pallas_point_multiply(esk, &pk_d_point, &shared_point);
    pallas_point_to_bytes(&shared_point, shared);

    blake2b_state ctx = {0};
    blake2b_InitPersonal(
        &ctx, sizeof(key), ZCASH_ORCHARD_KDF_PERSONAL, ZCASH_PERSONAL_SIZE);
    blake2b_Update(&ctx, shared, sizeof(shared));
    blake2b_Update(&ctx, action->epk, sizeof(action->epk));
    blake2b_Final(&ctx, key, sizeof(key));

    // Sym: section 5.4.3 "Symmetric Encryption", p.95
    // ChaCha20-Poly1305 with a zero nonce and no associated data
    chacha20poly1305_ctx cipher = {0};
    rfc7539_init(&cipher, key, nonce);
    chacha20poly1305_decrypt(
        &cipher, action->enc_ciphertext, plaintext, sizeof(plaintext));
    rfc7539_finish(&cipher, 0, sizeof(plaintext), tag);
    memzero(&cipher, sizeof(cipher));

    // leadByte 0x03 (section 3.2.1, p.17), then d, v and rseed: section 5.5
    // "Encodings of Note Plaintexts and Memo Fields", p.119
    uint8_t value_le[8] = {0};
    for (int i = 0; i < 8; i++) {
      value_le[i] = (uint8_t)(value >> (8 * i));
    }
    status =
        (0 == memcmp(tag,
                     action->enc_ciphertext + ZCASH_NOTE_PLAINTEXT_SIZE,
                     sizeof(tag)) &&
         ZCASH_IRONWOOD_NOTE_LEAD == plaintext[0] &&
         0 == memcmp(
                  plaintext + ZCASH_NOTE_D_OFFSET, d, ZCASH_DIVERSIFIER_SIZE) &&
         0 == memcmp(plaintext + ZCASH_NOTE_V_OFFSET,
                     value_le,
                     sizeof(value_le)) &&
         0 == memcmp(plaintext + ZCASH_NOTE_RSEED_OFFSET,
                     rseed,
                     ZCASH_RSEED_SIZE));
  }

  memzero(shared, sizeof(shared));
  memzero(key, sizeof(key));
  memzero(plaintext, sizeof(plaintext));
  mpz_curve_point_clear(&pk_d_point);
  mpz_curve_point_clear(&shared_point);
  return status;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool zcash_verify_ironwood_output(const char *ua,
                                  uint64_t value,
                                  const uint8_t *rseed,
                                  const zcash_ironwood_action_t *action) {
  // sender steps of Zcash Protocol Spec v2026.9.1 [NU7], section 4.7.3
  // "Sending Notes (Orchard)", p.50-51 (see header)
  uint8_t d[ZCASH_DIVERSIFIER_SIZE] = {0};
  uint8_t pk_d[ZCASH_PK_D_SIZE] = {0};
  uint8_t g_d[PALLAS_ENCODING_SIZE] = {0};
  uint8_t psi[PALLAS_ENCODING_SIZE] = {0};
  uint8_t cmx[PALLAS_ENCODING_SIZE] = {0};
  uint8_t epk[PALLAS_ENCODING_SIZE] = {0};
  uint8_t wide[PALLAS_WIDE_SIZE] = {0};
  uint8_t value_le[8] = {0};

  if (NULL == ua || NULL == rseed || NULL == action ||
      !zcash_ua_get_orchard_receiver(ua, d, pk_d)) {
    return false;
  }
  for (int i = 0; i < 8; i++) {
    value_le[i] = (uint8_t)(value >> (8 * i));
  }

  pallas_init();
  mpz_t rho, scalar;
  mpz_curve_point g_d_point, epk_point;
  mpz_init(rho);
  mpz_init(scalar);
  mpz_curve_point_init(&g_d_point);
  mpz_curve_point_init(&epk_point);

  // DiversifyHash^Orchard: section 5.4.1.6, p.85
  // g_d = DiversifyHash(d), rho = nf of the action
  pallas_hash_to_curve(ZCASH_DIVERSIFY_HASH_DOMAIN, d, sizeof(d), &g_d_point);
  pallas_point_to_bytes(&g_d_point, g_d);
  bool status = !mpz_curve_point_is_infinity(&g_d_point) &&
                pallas_base_from_bytes(action->nf, rho);

  if (status) {
    // ToBase and ToScalar: section 4.2.3 "Orchard Key Components", p.40
    // psi = ToBase(PRF^expand(rseed, [0x09] || rho))
    const uint8_t sep_psi = ZCASH_PRF_PSI;
    const uint8_t *psi_parts[] = {&sep_psi, action->nf};
    const size_t psi_sizes[] = {1, ZCASH_ACTION_FIELD_SIZE};
    prf_expand(rseed, psi_parts, psi_sizes, 2, wide);
    pallas_to_base(wide, scalar);
    pallas_fe_to_bytes(scalar, psi);

    // rcm for leadByte 0x03: section 4.7.3, p.50-51
    // rcm = ToScalar(PRF^expand(rseed, [0x0B] || g_d || pk_d || v || rho ||
    // psi))
    const uint8_t sep_rcm = ZCASH_PRF_RCM_V3;
    const uint8_t *rcm_parts[] = {
        &sep_rcm, g_d, pk_d, value_le, action->nf, psi};
    const size_t rcm_sizes[] = {1,
                                sizeof(g_d),
                                sizeof(pk_d),
                                sizeof(value_le),
                                ZCASH_ACTION_FIELD_SIZE,
                                sizeof(psi)};
    prf_expand(rseed, rcm_parts, rcm_sizes, 6, wide);
    pallas_to_scalar(wide, scalar);

    status = zcash_sinsemilla_note_commit(
                 g_d, pk_d, value, action->nf, psi, scalar, cmx) &&
             0 == memcmp(cmx, action->cmx, sizeof(cmx));
  }

  if (status) {
    // esk: section 4.7.3, p.50-51; epk: section 4.20.1, p.73-74
    // esk = ToScalar(PRF^expand(rseed, [0x04] || rho)), epk = [esk] g_d
    const uint8_t sep_esk = ZCASH_PRF_ESK;
    const uint8_t *esk_parts[] = {&sep_esk, action->nf};
    const size_t esk_sizes[] = {1, ZCASH_ACTION_FIELD_SIZE};
    prf_expand(rseed, esk_parts, esk_sizes, 2, wide);
    pallas_to_scalar(wide, scalar);
    status = 0 != mpz_cmp_ui(scalar, 0);
  }
  if (status) {
    pallas_point_multiply(scalar, &g_d_point, &epk_point);
    pallas_point_to_bytes(&epk_point, epk);
    status = 0 == memcmp(epk, action->epk, sizeof(epk)) &&
             check_ciphertext(scalar, pk_d, d, value, rseed, action);
  }

  memzero(wide, sizeof(wide));
  mpz_clear(rho);
  mpz_clear(scalar);
  mpz_curve_point_clear(&g_d_point);
  mpz_curve_point_clear(&epk_point);
  pallas_clear();
  return status;
}
