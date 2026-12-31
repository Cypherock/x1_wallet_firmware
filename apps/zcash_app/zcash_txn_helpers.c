/**
 * @file    zcash_txn_helpers.c
 * @author  Cypherock X1 Team
 * @brief   Helper functions for the Zcash app for txn signing flow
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

#include "zcash_txn_helpers.h"

#include <string.h>

#include "bignum.h"
#include "blake2b.h"
#include "memzero.h"
#include "utils.h"
#include "zcash_context.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define ZCASH_DIGEST_SIZE 32
#define ZCASH_PERSONAL_SIZE 16
// compact size marker for a 2-byte length
#define ZCASH_COMPACT_SIZE_U16 0xfd
// cv nf rk cmx epk, 32 bytes each
#define ZCASH_ACTION_FIELDS_SIZE 160
#define ZCASH_ENC_COMPACT_SIZE 52
#define ZCASH_ENC_MEMO_SIZE 512
#define ZCASH_ENC_TAIL_SIZE 16
#define ZCASH_MEMO_READ_SIZE 128
#define ZCASH_ANCHOR_SIZE 32
#define ZCASH_SIGNATURE_SIZE 64

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Initializes BLAKE2b-256 with the 16-byte ZIP 244 personalization
 *
 * @param ctx Reference to the blake2b state
 * @param personal 16-byte personalization string
 */
static void zcash_blake2b_init(blake2b_state *ctx, const char *personal);

/**
 * @brief Serializes the 64-bit value in little-endian
 *
 * @param buffer Output buffer of 8 bytes
 * @param value The value to be serialized
 */
static void write_le_64(uint8_t *buffer, uint64_t value);

/**
 * @brief Reads bytes of the bundle from the stream and tracks consumed size
 *
 * @param stream Reference to the byte stream
 * @param buffer Output buffer, at least length bytes
 * @param length Number of bytes to read
 * @param consumed Running count of bytes read from the bundle
 *
 * @return bool Indicating if the bytes were read
 */
static bool read_bundle(byte_stream_t *stream,
                        uint8_t *buffer,
                        uint32_t length,
                        uint32_t *consumed);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void zcash_blake2b_init(blake2b_state *ctx, const char *personal) {
  // "All digests are personalized BLAKE2b-256 hashes": ZIP 244 section
  // #digests
  blake2b_InitPersonal(ctx, ZCASH_DIGEST_SIZE, personal, ZCASH_PERSONAL_SIZE);
}

static void write_le_64(uint8_t *buffer, uint64_t value) {
  write_le(buffer, (uint32_t)value);
  write_le(buffer + 4, (uint32_t)(value >> 32));
}

static bool read_bundle(byte_stream_t *stream,
                        uint8_t *buffer,
                        uint32_t length,
                        uint32_t *consumed) {
  // fields are read in the Ironwood bundle order of ZIP 229 section
  // #transactionformat
  if (BYTE_STREAM_SUCCESS != read_byte_stream(stream, buffer, length)) {
    return false;
  }
  *consumed += length;
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void zcash_init_digest_cache(zcash_txn_context_t *context) {
  // ZIP 244 txid nodes T.1 and T.2a to T.2c, reused for the signature digest
  // as S.1, S.2b, S.2e and S.2f, plus S.2c and S.2d (see header)
  uint8_t buffer[20] = {0};
  blake2b_state ctx = {0};
  zcash_digest_cache_t *cache = &context->digest_cache;
  const zcash_sign_txn_metadata_t *meta = &context->metadata;

  // T.1 header_digest (T.1a to T.1e)
  // header || version group id || branch id || lock time || expiry height
  if (ZCASH_TXN_V6 == meta->version) {
    write_le(buffer, ZCASH_TXN_V6_HEADER);
    write_le(buffer + 4, ZCASH_TXN_V6_VERSION_GROUP_ID);
  } else {
    write_le(buffer, ZCASH_TXN_V5_HEADER);
    write_le(buffer + 4, ZCASH_TXN_V5_VERSION_GROUP_ID);
  }
  write_le(buffer + 8, meta->consensus_branch_id);
  write_le(buffer + 12, meta->lock_time);
  write_le(buffer + 16, meta->expiry_height);
  blake2b_Personal(buffer,
                   20,
                   "ZTxIdHeadersHash",
                   ZCASH_PERSONAL_SIZE,
                   cache->header,
                   ZCASH_DIGEST_SIZE);

  // T.2a prevouts_digest (S.2b prevouts_sig_digest)
  zcash_blake2b_init(&ctx, "ZTxIdPrevoutHash");
  for (uint32_t idx = 0; idx < meta->input_count; idx++) {
    blake2b_Update(&ctx, context->inputs[idx].prev_txn_hash, 32);
    write_le(buffer, context->inputs[idx].prev_output_index);
    blake2b_Update(&ctx, buffer, 4);
  }
  blake2b_Final(&ctx, cache->prevouts, ZCASH_DIGEST_SIZE);

  // T.2b sequence_digest (S.2e sequence_sig_digest)
  zcash_blake2b_init(&ctx, "ZTxIdSequencHash");
  for (uint32_t idx = 0; idx < meta->input_count; idx++) {
    write_le(buffer, context->inputs[idx].sequence);
    blake2b_Update(&ctx, buffer, 4);
  }
  blake2b_Final(&ctx, cache->sequence, ZCASH_DIGEST_SIZE);

  // T.2c outputs_digest (S.2f outputs_sig_digest)
  zcash_blake2b_init(&ctx, "ZTxIdOutputsHash");
  for (uint32_t idx = 0; idx < meta->output_count; idx++) {
    const zcash_sign_txn_output_t *output = &context->outputs[idx];
    write_le_64(buffer, output->value);
    // script size is limited by options to 67, fits the 1-byte compact size
    buffer[8] = output->script_pub_key.size;
    blake2b_Update(&ctx, buffer, 9);
    blake2b_Update(
        &ctx, output->script_pub_key.bytes, output->script_pub_key.size);
  }
  blake2b_Final(&ctx, cache->outputs, ZCASH_DIGEST_SIZE);

  // S.2c amounts_sig_digest
  zcash_blake2b_init(&ctx, "ZTxTrAmountsHash");
  for (uint32_t idx = 0; idx < meta->input_count; idx++) {
    write_le_64(buffer, context->inputs[idx].value);
    blake2b_Update(&ctx, buffer, 8);
  }
  blake2b_Final(&ctx, cache->amounts, ZCASH_DIGEST_SIZE);

  // S.2d scriptpubkeys_sig_digest
  zcash_blake2b_init(&ctx, "ZTxTrScriptsHash");
  for (uint32_t idx = 0; idx < meta->input_count; idx++) {
    const zcash_txn_input_t *input = &context->inputs[idx];
    buffer[0] = input->script_pub_key.size;
    blake2b_Update(&ctx, buffer, 1);
    blake2b_Update(
        &ctx, input->script_pub_key.bytes, input->script_pub_key.size);
  }
  blake2b_Final(&ctx, cache->scripts, ZCASH_DIGEST_SIZE);

  cache->filled = true;
}

bool zcash_digest_ironwood_bundle(byte_stream_t *stream,
                                  uint32_t bundle_size,
                                  const uint32_t *action_indices,
                                  uint32_t index_count,
                                  zcash_ironwood_action_t *actions,
                                  uint8_t *digest,
                                  int64_t *value_balance) {
  // ironwood_digest_v6 has the structure of orchard_digest_v6 (ZIP 244 T.4
  // without the anchor) with Ironwood personalizations: ZIP 229 sections
  // #ironwoodcomponentdigest and #anchorcommitmentversion6 (see header)
  uint8_t buffer[ZCASH_ACTION_FIELDS_SIZE] = {0};
  uint8_t action_digest[ZCASH_DIGEST_SIZE] = {0};
  uint32_t consumed = 0;
  blake2b_state bundle_ctx = {0};
  blake2b_state compact_ctx = {0};
  blake2b_state memos_ctx = {0};
  blake2b_state noncompact_ctx = {0};

  if (NULL == stream || NULL == digest || NULL == value_balance ||
      (0 < index_count && (NULL == action_indices || NULL == actions)) ||
      !read_bundle(stream, buffer, 1, &consumed)) {
    return false;
  }

  // output-only bundles always carry at least one action
  uint32_t action_count = buffer[0];
  if (0 == action_count || ZCASH_MAX_IRONWOOD_ACTIONS < action_count) {
    return false;
  }
  for (uint32_t i = 0; i < index_count; i++) {
    if (action_count <= action_indices[i]) {
      // a declared shielded output must be in the bundle
      return false;
    }
  }

  zcash_blake2b_init(&bundle_ctx, "ZTxIdIronwd_H_v6");
  // T.4a actions compact, T.4b actions memos, T.4c actions noncompact
  zcash_blake2b_init(&compact_ctx, "ZTxIdIrnActCH_v6");
  zcash_blake2b_init(&memos_ctx, "ZTxIdIrnActMH_v6");
  zcash_blake2b_init(&noncompact_ctx, "ZTxIdIrnActNH_v6");

  for (uint32_t idx = 0; idx < action_count; idx++) {
    // the captured copy of this action, if a declared output refers to it
    zcash_ironwood_action_t *capture = NULL;
    for (uint32_t i = 0; i < index_count; i++) {
      if (idx == action_indices[i]) {
        capture = &actions[i];
      }
    }

    // cv(0) nf(32) rk(64) cmx(96) epk(128)
    if (!read_bundle(stream, buffer, ZCASH_ACTION_FIELDS_SIZE, &consumed)) {
      return false;
    }
    if (NULL != capture) {
      memcpy(capture->nf, buffer + 32, ZCASH_ACTION_FIELD_SIZE);
      memcpy(capture->cmx, buffer + 96, ZCASH_ACTION_FIELD_SIZE);
      memcpy(capture->epk, buffer + 128, ZCASH_ACTION_FIELD_SIZE);
    }
    // T.4a nullifier, cmx and ephemeralKey; T.4c cv and rk
    blake2b_Update(&compact_ctx, buffer + 32, 32);
    blake2b_Update(&compact_ctx, buffer + 96, 64);
    blake2b_Update(&noncompact_ctx, buffer, 32);
    blake2b_Update(&noncompact_ctx, buffer + 64, 32);

    // enc_ciphertext: 52 compact bytes, 512 memo bytes, 16 tag bytes
    if (!read_bundle(stream, buffer, ZCASH_ENC_COMPACT_SIZE, &consumed)) {
      return false;
    }
    // T.4a encCiphertext[..52], then T.4b encCiphertext[52..564]
    blake2b_Update(&compact_ctx, buffer, ZCASH_ENC_COMPACT_SIZE);
    if (NULL != capture) {
      memcpy(capture->enc_ciphertext, buffer, ZCASH_ENC_COMPACT_SIZE);
    }
    for (uint32_t part = 0; part < ZCASH_ENC_MEMO_SIZE / ZCASH_MEMO_READ_SIZE;
         part++) {
      if (!read_bundle(stream, buffer, ZCASH_MEMO_READ_SIZE, &consumed)) {
        return false;
      }
      blake2b_Update(&memos_ctx, buffer, ZCASH_MEMO_READ_SIZE);
      if (NULL != capture) {
        memcpy(capture->enc_ciphertext + ZCASH_ENC_COMPACT_SIZE +
                   part * ZCASH_MEMO_READ_SIZE,
               buffer,
               ZCASH_MEMO_READ_SIZE);
      }
    }
    if (!read_bundle(stream, buffer, ZCASH_ENC_TAIL_SIZE, &consumed) ||
        !read_bundle(stream,
                     buffer + ZCASH_ENC_TAIL_SIZE,
                     ZCASH_OUT_CIPHERTEXT_SIZE,
                     &consumed)) {
      return false;
    }
    // T.4c encCiphertext[564..] and outCiphertext
    blake2b_Update(&noncompact_ctx,
                   buffer,
                   ZCASH_ENC_TAIL_SIZE + ZCASH_OUT_CIPHERTEXT_SIZE);
    if (NULL != capture) {
      memcpy(capture->enc_ciphertext + ZCASH_ENC_COMPACT_SIZE +
                 ZCASH_ENC_MEMO_SIZE,
             buffer,
             ZCASH_ENC_TAIL_SIZE);
    }
  }

  blake2b_Final(&compact_ctx, action_digest, ZCASH_DIGEST_SIZE);
  blake2b_Update(&bundle_ctx, action_digest, ZCASH_DIGEST_SIZE);
  blake2b_Final(&memos_ctx, action_digest, ZCASH_DIGEST_SIZE);
  blake2b_Update(&bundle_ctx, action_digest, ZCASH_DIGEST_SIZE);
  blake2b_Final(&noncompact_ctx, action_digest, ZCASH_DIGEST_SIZE);
  blake2b_Update(&bundle_ctx, action_digest, ZCASH_DIGEST_SIZE);

  // T.4d flags and T.4e valueBalance
  // flags and value balance; the anchor is not part of the v6 txid digest
  if (!read_bundle(stream, buffer, 1 + 8, &consumed)) {
    return false;
  }
  blake2b_Update(&bundle_ctx, buffer, 1 + 8);
  *value_balance = (int64_t)U64_READ_LE_ARRAY(buffer + 1);
  blake2b_Final(&bundle_ctx, digest, ZCASH_DIGEST_SIZE);

  // anchor and the compact size of the proof
  if (!read_bundle(stream, buffer, ZCASH_ANCHOR_SIZE + 1, &consumed)) {
    return false;
  }
  uint32_t proof_size = buffer[ZCASH_ANCHOR_SIZE];
  if (ZCASH_COMPACT_SIZE_U16 == proof_size) {
    if (!read_bundle(stream, buffer, 2, &consumed)) {
      return false;
    }
    proof_size = U16_READ_LE_ARRAY(buffer);
  } else if (ZCASH_COMPACT_SIZE_U16 < proof_size) {
    return false;
  }

  // proof, spend auth signature per action and the binding signature
  uint32_t tail_size = proof_size + (action_count + 1) * ZCASH_SIGNATURE_SIZE;
  if (consumed + tail_size != bundle_size ||
      BYTE_STREAM_SUCCESS != skip_byte_stream(stream, tail_size)) {
    return false;
  }
  return true;
}

bool zcash_digest_input(const zcash_txn_context_t *context,
                        const uint32_t index,
                        uint8_t *digest) {
  // ZIP 244 signature digest S.1 to S.4 for SIGHASH_ALL, with the Ironwood
  // digest added for v6 by ZIP 229 (see header)
  // prevout(36) value(8) script size(1) script(<=67) sequence(4)
  uint8_t buffer[116] = {0};
  uint8_t txin_digest[ZCASH_DIGEST_SIZE] = {0};
  uint8_t transparent_digest[ZCASH_DIGEST_SIZE] = {0};
  uint8_t empty_digest[ZCASH_DIGEST_SIZE] = {0};
  char personal[ZCASH_PERSONAL_SIZE] = "ZcashTxHash_";
  blake2b_state ctx = {0};
  const zcash_digest_cache_t *cache = &context->digest_cache;
  const zcash_txn_input_t *input = &context->inputs[index];

  if (false == cache->filled || index >= context->metadata.input_count) {
    return false;
  }

  // S.2g txin_sig_digest (S.2g.i to S.2g.iv)
  // prevout || value || script (compact size + script) || sequence
  uint8_t script_size = input->script_pub_key.size;
  memcpy(buffer, input->prev_txn_hash, 32);
  write_le(buffer + 32, input->prev_output_index);
  write_le_64(buffer + 36, input->value);
  buffer[44] = script_size;
  memcpy(buffer + 45, input->script_pub_key.bytes, script_size);
  write_le(buffer + 45 + script_size, input->sequence);
  blake2b_Personal(buffer,
                   49 + script_size,
                   "Zcash___TxInHash",
                   ZCASH_PERSONAL_SIZE,
                   txin_digest,
                   ZCASH_DIGEST_SIZE);

  // S.2 transparent_sig_digest, S.2a hash_type first
  buffer[0] = ZCASH_SIGHASH_ALL;
  zcash_blake2b_init(&ctx, "ZTxIdTranspaHash");
  blake2b_Update(&ctx, buffer, 1);
  blake2b_Update(&ctx, cache->prevouts, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, cache->amounts, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, cache->scripts, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, cache->sequence, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, cache->outputs, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, txin_digest, ZCASH_DIGEST_SIZE);
  blake2b_Final(&ctx, transparent_digest, ZCASH_DIGEST_SIZE);

  // signature digest root: "ZcashTxHash_" || CONSENSUS_BRANCH_ID
  // personalization ends with the consensus branch id, little-endian
  write_le((uint8_t *)personal + 12, context->metadata.consensus_branch_id);
  zcash_blake2b_init(&ctx, personal);
  blake2b_Update(&ctx, cache->header, ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, transparent_digest, ZCASH_DIGEST_SIZE);
  // S.3 sapling_digest of an empty bundle
  // empty Sapling bundle
  blake2b_Personal(NULL,
                   0,
                   "ZTxIdSaplingHash",
                   ZCASH_PERSONAL_SIZE,
                   empty_digest,
                   ZCASH_DIGEST_SIZE);
  blake2b_Update(&ctx, empty_digest, ZCASH_DIGEST_SIZE);
  if (ZCASH_TXN_V6 == context->metadata.version) {
    // S.4 orchard_digest_v6, then ironwood_digest_v6 (ZIP 229)
    // empty Orchard bundle, then the Ironwood bundle (to_hash_v6)
    blake2b_Personal(NULL,
                     0,
                     "ZTxIdOrchardH_v6",
                     ZCASH_PERSONAL_SIZE,
                     empty_digest,
                     ZCASH_DIGEST_SIZE);
    blake2b_Update(&ctx, empty_digest, ZCASH_DIGEST_SIZE);
    blake2b_Update(&ctx, cache->ironwood, ZCASH_DIGEST_SIZE);
  } else {
    // S.4 orchard_digest
    // empty Orchard bundle
    blake2b_Personal(NULL,
                     0,
                     "ZTxIdOrchardHash",
                     ZCASH_PERSONAL_SIZE,
                     empty_digest,
                     ZCASH_DIGEST_SIZE);
    blake2b_Update(&ctx, empty_digest, ZCASH_DIGEST_SIZE);
  }
  blake2b_Final(&ctx, digest, ZCASH_DIGEST_SIZE);
  return true;
}
