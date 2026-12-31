/**
 * @file    zcash_note.h
 * @author  Cypherock X1 Team
 * @brief   Verification of Zcash Ironwood output notes
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_NOTE_H
#define ZCASH_NOTE_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

#include "zcash_context.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

#define ZCASH_ACTION_FIELD_SIZE 32

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/**
 * @brief The fields of an Ironwood action needed to verify its output note.
 */
typedef struct {
  uint8_t nf[ZCASH_ACTION_FIELD_SIZE];
  uint8_t cmx[ZCASH_ACTION_FIELD_SIZE];
  uint8_t epk[ZCASH_ACTION_FIELD_SIZE];
  uint8_t enc_ciphertext[ZCASH_ENC_CIPHERTEXT_SIZE];
} zcash_ironwood_action_t;

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Verifies that the action creates a note of the value for the Orchard
 * receiver of the unified address, and that the receiver can decrypt it.
 * @details Recomputes from the address, the value and rseed: the note
 * commitment cmx (V3 rcm of ZIP 2005), the ephemeral key epk and decrypts the
 * note ciphertext to compare its plaintext. rho of the note is the action's
 * nullifier.
 * Zcash Protocol Spec v2026.9.1 [NU7],
 * https://zips.z.cash/protocol/protocol.pdf
 * - Sender steps (g_d = DiversifyHash(d), rho = nf_old, esk = H^esk [0x04],
 *   psi = H^psi [0x09], rcm = H^rcm [0x0B] for leadByte 0x03, cmx): section
 *   4.7.3 "Sending Notes (Orchard)", p.50-51
 * - epk = [esk] g_d, sharedSecret = [esk] pk_d, K_enc = KDF, C_enc =
 *   Sym.Encrypt: section 4.20.1 "Encryption (Sapling and Orchard)", p.73-74
 * - KDF = BLAKE2b-256("Zcash_OrchardKDF", repr_P(sharedSecret) || epk):
 *   section 5.4.5.6 "Orchard Key Derivation", p.97
 * - Sym = AEAD_CHACHA20_POLY1305, empty associated data, all-zero nonce:
 *   section 5.4.3 "Symmetric Encryption", p.95
 * - PRF^expand = BLAKE2b-512("Zcash_ExpandSeed", rseed || t): section 5.4.2
 *   "Pseudo Random Functions", p.93
 * - Ironwood leadByte 0x03: section 3.2.1 "Note Plaintexts and Memo Fields",
 *   p.17. Plaintext layout (leadByte, d, v, rseed, memo): section 5.5
 *   "Encodings of Note Plaintexts and Memo Fields", p.119
 *
 * @param[in] ua The unified address shown to the user
 * @param[in] value The value of the note in zatoshi
 * @param[in] rseed The note's random seed, ZCASH_RSEED_SIZE bytes
 * @param[in] action The action holding the note
 *
 * @return bool Indicating if the action matches the declared output
 */
bool zcash_verify_ironwood_output(const char *ua,
                                  uint64_t value,
                                  const uint8_t *rseed,
                                  const zcash_ironwood_action_t *action);

#endif /* ZCASH_NOTE_H */
