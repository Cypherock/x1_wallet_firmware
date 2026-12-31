/**
 * @file    zcash_txn_helpers.h
 * @author  Cypherock X1 Team
 * @brief   Helper functions for the Zcash app for txn signing flow
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_TXN_HELPERS_H
#define ZCASH_TXN_HELPERS_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

#include "byte_stream.h"
#include "zcash_priv.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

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
 * @brief Computes the ZIP 244 digests shared by every input.
 * @details Fills header, prevouts, sequence, outputs, amounts and scripts
 * digests of context->digest_cache. The Ironwood digest is filled separately
 * by zcash_digest_ironwood_bundle(). Refer https://zips.z.cash/zip-0244
 * sections T.1 to T.2c (#txid-digest-1) and S.2a to S.2g (#signature-digest-1)
 *
 * @param context Reference to the transaction context with metadata, inputs
 * and outputs populated
 */
void zcash_init_digest_cache(zcash_txn_context_t *context);

/**
 * @brief Parses the serialized Ironwood bundle from the stream and computes
 * its txid digest (ZTxIdIronwd_H_v6).
 * @details The bundle is read exactly once while streaming; actions are hashed
 * into the compact, memos and non-compact digests. The anchor, proof and
 * signatures are skipped as they are not part of the v6 txid digest.
 * Refer https://zips.z.cash/zip-0229#ironwoodcomponentdigest and the
 * personalization table (ZTxIdIronwd_H_v6 "omits anchorIronwood",
 * ZTxIdIrnActCH_v6, ZTxIdIrnActMH_v6, ZTxIdIrnActNH_v6) in
 * https://zips.z.cash/zip-0229#anchorcommitmentversion6
 *
 * The actions at action_indices are copied into actions while streaming, for
 * the on-device verification of the declared shielded outputs.
 *
 * @param stream Reference to the byte stream holding the bundle
 * @param bundle_size Declared size of the serialized bundle in bytes
 * @param action_indices Indices of the actions to capture
 * @param index_count Number of entries in action_indices
 * @param actions Output, one captured action per entry of action_indices
 * @param digest Output buffer of 32 bytes for the bundle digest
 * @param value_balance Output for the value balance of the bundle
 *
 * @return bool Indicating if the bundle was parsed, its size matched and
 * every requested action exists
 */
bool zcash_digest_ironwood_bundle(byte_stream_t *stream,
                                  uint32_t bundle_size,
                                  const uint32_t *action_indices,
                                  uint32_t index_count,
                                  zcash_ironwood_action_t *actions,
                                  uint8_t *digest,
                                  int64_t *value_balance);

/**
 * @brief Computes the ZIP 244 signature digest of the transparent input.
 * @details Only SIGHASH_ALL is supported. For v6 the root additionally commits
 * to the Ironwood bundle digest.
 * v5: https://zips.z.cash/zip-0244#signature-digest-1 (S.1 to S.4)
 * v6: ZIP 229 section "Transaction Identifiers, Auth Digests, and Signature
 * Digests", https://zips.z.cash/zip-0229 ("computed as in ZIP 244, with two
 * changes: an Ironwood component digest is added ...").
 * Zcash Protocol Spec v2026.9.1 [NU7], section 4.10 "SIGHASH Transaction
 * Hashing", p.55: v5 uses ZIP-244, v6 uses ZIP-229.
 *
 * @param context Reference to the transaction context with digest cache filled
 * @param index Index of the input to compute the digest for
 * @param digest Output buffer of 32 bytes for the signature digest
 *
 * @return bool Indicating if the digest was computed
 */
bool zcash_digest_input(const zcash_txn_context_t *context,
                        uint32_t index,
                        uint8_t *digest);

#endif /* ZCASH_TXN_HELPERS_H */
