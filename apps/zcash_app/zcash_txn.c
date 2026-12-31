/**
 * @file    zcash_txn.c
 * @author  Cypherock X1 Team
 * @brief   Source file to handle transaction signing logic for Zcash protocol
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

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "bignum.h"
#include "bip32.h"
#include "byte_stream.h"
#include "coin_utils.h"
#include "common.pb.h"
#include "composable_app_queue.h"
#include "constant_texts.h"
#include "core_session.h"
#include "curves.h"
#include "ecdsa.h"
#include "exchange_main.h"
#include "reconstruct_wallet_flow.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_delay.h"
#include "utils.h"
#include "wallet_list.h"
#include "zcash_api.h"
#include "zcash_helpers.h"
#include "zcash_note.h"
#include "zcash_priv.h"
#include "zcash_script.h"
#include "zcash_txn_helpers.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/
/// Highest change address index accepted (non-hardened, scannable)
#define ZCASH_MAX_CHANGE_INDEX 0xFFFFF

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

typedef zcash_sign_txn_signature_response_signature_t der_sig_t;

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Checks if the provided query contains expected request.
 * @details The function performs the check on the request type and if the check
 * fails, then it will send an error to the host zcash app and return false.
 *
 * @param query Reference to an instance of zcash_query_t containing query
 * received from host app
 * @param which_request The expected request type enum
 *
 * @return bool Indicating if the check succeeded or failed
 * @retval true If the query contains the expected request
 * @retval false If the query does not contain the expected request
 */
static bool check_which_request(const zcash_query_t *query,
                                pb_size_t which_request);

/**
 * @brief Validates the derivation path received in the request from host
 * @details The function validates the provided account derivation path in the
 * request. If invalid path is detected, the function will send an error to the
 * host and return false.
 *
 * @param request Reference to an instance of zcash_sign_txn_request_t
 * @return bool Indicating if the verification passed or failed
 * @retval true If all the derivation path entries are valid
 * @retval false If any of the derivation path entries are invalid
 */
static bool validate_request_data(const zcash_sign_txn_request_t *request);

/**
 * @brief The function prepares and sends empty responses
 *
 * @param which_response Constant value for the response type to be sent
 */
static void send_response(pb_size_t which_response);

/**
 * @brief Takes already received and decoded query for the user confirmation.
 * @details The function will verify if the query contains the ZCASH_SIGN_TXN
 * type of request. Additionally, the wallet-id is validated for sanity and the
 * derivation path for the account is also validated. After the validations,
 * user is prompted about the action for confirmation. The function also
 * duplicates the data from query into the zcash_txn_context for further
 * processing.
 *
 * @param query Constant reference to the decoded query received from the host
 *
 * @return bool Indicating if the function actions succeeded or failed
 * @retval true If all the validation and user confirmation was positive
 * @retval false If any of the validation or user confirmation was negative
 */
static bool handle_initiate_query(const zcash_query_t *query);

/**
 * @brief Handles fetching of the metadata/top-level transaction elements
 * @details The function waits on USB event then decoding and validation of the
 * received query. Post validation, based on the values in the query, the
 * function allocates memory for storing inputs, outputs & shielded outputs in
 * zcash_txn_context. Only v5 (transparent) and v6 (transparent with an
 * Ironwood bundle) transactions are accepted.
 *
 * @param query Reference to storage for decoding query from host
 *
 * @return bool Indicating if the function actions succeeded or failed
 */
static bool fetch_transaction_meta(zcash_query_t *query);

/**
 * @brief Fetches each transparent input
 * @details The function fetches inputs as per the declared input count in
 * zcash_txn_context. Unlike btc, no previous transaction is needed as the ZIP
 * 244 signature digest commits to the value and script of every input.
 *
 * @param query Reference to an instance of zcash_query_t for storing the
 * transient inputs.
 *
 * @return bool Indicating if all the inputs are received and valid
 */
static bool fetch_valid_input(zcash_query_t *query);

/**
 * @brief Fetches the transparent outputs list for the transaction
 * @details The function refers to the number of outputs declared in the
 * zcash_txn_context. It will also duplicate the received output.
 *
 * @param query Reference to an instance of zcash_query_t for storing the
 * transient outputs.
 *
 * @return bool Indicating if all the outputs were fetched
 */
static bool fetch_valid_output(zcash_query_t *query);

/**
 * @brief Fetches the shielded (Ironwood) outputs declared by the host
 * @details The address and value of each shielded output is shown to the user.
 * The total value is later matched against the value balance of the Ironwood
 * bundle.
 *
 * @param query Reference to an instance of zcash_query_t for storing the
 * transient shielded outputs.
 *
 * @return bool Indicating if all the shielded outputs were fetched
 */
static bool fetch_shielded_output(zcash_query_t *query);

/**
 * @brief Writer for the byte stream which fetches the next bundle chunk
 * @details Acknowledges the current chunk to the host and receives the next
 * one into the hoisted query.
 *
 * @param stream Reference to the byte stream to be refilled
 *
 * @return byte_stream_writer_status_e Status of the refill
 */
static byte_stream_writer_status_e fetch_more_chunks(byte_stream_t *stream);

/**
 * @brief Fetches the serialized Ironwood bundle in chunks and computes its
 * digest
 * @details The bundle is streamed through zcash_digest_ironwood_bundle(). The
 * function ensures the bundle only moves value into the shielded pool and the
 * moved value equals the sum of the declared shielded outputs.
 *
 * @param query Reference to an instance of zcash_query_t for storing the
 * transient chunks.
 *
 * @return bool Indicating if the bundle was fetched and valid
 */
static bool fetch_ironwood_bundle(zcash_query_t *query);

/**
 * @brief Verifies every declared shielded output against its Ironwood action
 * @details The host is not trusted with the shielded receiver: for each output
 * the device recomputes the note commitment, the ephemeral key and decrypts
 * the note from the unified address, value and rseed. A mismatch aborts the
 * flow before anything is shown to the user.
 *
 * @return bool Indicating if all the shielded outputs are verified
 */
static bool verify_shielded_outputs();

/**
 * @brief Aggregates user consent for all outputs and the transaction fee
 * @details The function encodes all the transparent receiver addresses along
 * with their corresponding value. Shielded receivers are shown with their
 * unified address, verified by verify_shielded_outputs(). It also calculates
 * the transaction fee and warns for a fee above ZCASH_FEE_WARN_THRESHOLD.
 *
 * @return bool Indicating if the user confirmed the transaction
 */
static bool get_user_verification();

/**
 * @brief Validates the change output for an exact match with wallet's derived
 * change address.
 * @details The function ensures that the change output is spendable by the
 * wallet by verifying the raw public address in the output script. The function
 * ensures all its local HDNode instances are cleared before exit.
 *
 * @param acc_node Reference to the valid account node
 * @return bool Indicating if the validation passed.
 */
static bool validate_change_address(const HDNode *acc_node);

/**
 * @brief Signs all the inputs following SIGHASH_ALL type.
 * @details The function internally calls wallet reconstruction sub-flow to get
 * access to the seed. Each input is signed with the private key derived at the
 * specified path after checking the key owns the input script. The function
 * will ensure clearing of all the keys and other sensitive data before exiting.
 * Zcash Protocol Spec v2026.9.1 [NU7],
 * https://zips.z.cash/protocol/protocol.pdf section 4.1.7 "Signature", p.30:
 * script signatures are ECDSA on secp256k1.
 * Section 7.12 "Bitcoin Improvement Proposals", p.155: [BIP-66] (strict DER)
 * applies, hence the DER encoding. Hash type: SIGHASH_ALL (0x01),
 * https://zips.z.cash/zip-0244#s-2a-hash-type
 * Gap: no Zcash doc requires low-S signatures.
 *
 * @param signatures Reference to the buffer for storing DER signatures of all
 * the inputs.
 *
 * @return bool Indicating if all the inputs were signed
 */
static bool sign_input(der_sig_t *signatures);

/**
 * @brief Sends the generated signatures to the host one-at-a-time
 *
 * @param query Reference to an instance of zcash_query_t to store transient
 * requests from the host
 * @param sigs Reference to a list of prepared DER signatures
 *
 * @return bool Indicating if all the signatures were sent to the host
 */
static bool send_signature(zcash_query_t *query, const der_sig_t *sigs);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

// This variable is needed for the exchange flow and needs to maintain its state
// across function calls.
static bool use_signature_verification = false;
static zcash_txn_context_t *zcash_txn_context = NULL;
static const common_chunk_payload_t *payload = NULL;
static zcash_query_t *hoisted_query = NULL;
// set when fetching a bundle chunk failed; the host was already answered
static bool chunk_fetch_failed = false;

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool check_which_request(const zcash_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->sign_txn.which_request) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static bool validate_request_data(const zcash_sign_txn_request_t *request) {
  bool status = true;

  if (ZCASH_ACC_XPUB_DEPTH != request->initiate.derivation_path_count ||
      !zcash_derivation_path_guard(request->initiate.derivation_path,
                                   request->initiate.derivation_path_count)) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    status = false;
  }

  caq_node_data_t data = {.applet_id = get_applet_id()};

  memzero(data.params, sizeof(data.params));
  memcpy(data.params,
         request->initiate.wallet_id,
         sizeof(request->initiate.wallet_id));
  data.params[32] = EXCHANGE_FLOW_TAG_SEND;

  use_signature_verification = exchange_app_validate_caq(data);

  return status;
}

static void send_response(const pb_size_t which_response) {
  zcash_result_t result = init_zcash_result(ZCASH_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = which_response;
  zcash_send_result(&result);
}

static bool handle_initiate_query(const zcash_query_t *query) {
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";

  if (!check_which_request(query, ZCASH_SIGN_TXN_REQUEST_INITIATE_TAG) ||
      !validate_request_data(&query->sign_txn) ||
      !get_wallet_name_by_id(query->sign_txn.initiate.wallet_id,
                             (uint8_t *)wallet_name,
                             zcash_send_error)) {
    return false;
  }

  snprintf(msg, sizeof(msg), UI_TEXT_BTC_SEND_PROMPT, ZCASH_NAME, wallet_name);
  // Take user consent to sign transaction for the wallet
  if (!core_confirmation(msg, zcash_send_error)) {
    return false;
  }

  set_app_flow_status(ZCASH_SIGN_TXN_STATUS_CONFIRM);
  memcpy(&zcash_txn_context->init_info,
         &query->sign_txn.initiate,
         sizeof(zcash_sign_txn_initiate_request_t));
  // fresh for this flow only; the host gets it signed by the server together
  // with the branch id, checked in fetch_transaction_meta()
  random_generate(zcash_txn_context->branch_id_nonce, ZCASH_NONCE_SIZE);
  zcash_result_t result = init_zcash_result(ZCASH_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = ZCASH_SIGN_TXN_RESPONSE_CONFIRMATION_TAG;
  memcpy(result.sign_txn.confirmation.nonce,
         zcash_txn_context->branch_id_nonce,
         ZCASH_NONCE_SIZE);
  // the key core_verify_server_signature() checks the grant with
  result.sign_txn.confirmation.key_index = SESSION_KEY_INDEX;
  zcash_send_result(&result);
  // show processing screen for a minimum duration (additional time will add due
  // to actual processing)
  delay_scr_init(ui_text_processing, DELAY_SHORT);
  return true;
}

static bool fetch_transaction_meta(zcash_query_t *query) {
  if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
      !check_which_request(query, ZCASH_SIGN_TXN_REQUEST_META_TAG)) {
    return false;
  }
  const zcash_sign_txn_metadata_t *meta = &query->sign_txn.meta;
  uint32_t in_count = meta->input_count;
  uint32_t out_count = meta->output_count;
  uint32_t shielded_count = meta->shielded_output_count;
  // v5 is transparent only; v6 must carry shielded outputs in its bundle
  bool v5_valid = (ZCASH_TXN_V5 == meta->version && 0 == shielded_count &&
                   0 == meta->ironwood_bundle_size);
  bool v6_valid = (ZCASH_TXN_V6 == meta->version && 0 < shielded_count &&
                   ZCASH_MAX_SHIELDED_OUTPUTS >= shielded_count &&
                   0 < meta->ironwood_bundle_size);
  // lock time and expiry are signed but not shown: no lock time, and an expiry
  // that is set and valid, so the transaction cannot be held back or pending
  // forever
  bool timing_valid = (0 == meta->lock_time && 0 < meta->expiry_height &&
                       ZCASH_MAX_EXPIRY_HEIGHT >= meta->expiry_height);
  // check important information for supported/compatibility; the branch id is
  // nonzero: https://zips.z.cash/zip-0225 "Common Transaction Fields"
  if (!timing_valid || ZCASH_SIGHASH_ALL != meta->sighash ||
      0 == meta->consensus_branch_id || (!v5_valid && !v6_valid) ||
      0 == in_count || (0 == out_count && 0 == shielded_count) ||
      ZCASH_MAX_INPUTS < in_count || ZCASH_MAX_OUTPUTS < out_count ||
      ZCASH_MAX_UTXO_SUM < (in_count + out_count)) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // The host supplies the branch id, so a network upgrade needs no firmware
  // update. The server signs it with this flow's nonce, so the host can neither
  // pick an id nor replay an old grant. A wrong id cannot move funds: the
  // signature digest commits to it (https://zips.z.cash/zip-0244 "Signature
  // Digest") and is invalid on any other branch (https://zips.z.cash/zip-0200
  // "Two-way replay protection").
  uint8_t grant[ZCASH_BRANCH_ID_GRANT_PREFIX_SIZE + sizeof(uint32_t) +
                ZCASH_NONCE_SIZE] = {0};
  memcpy(
      grant, ZCASH_BRANCH_ID_GRANT_PREFIX, ZCASH_BRANCH_ID_GRANT_PREFIX_SIZE);
  write_be(grant + ZCASH_BRANCH_ID_GRANT_PREFIX_SIZE,
           meta->consensus_branch_id);
  memcpy(grant + ZCASH_BRANCH_ID_GRANT_PREFIX_SIZE + sizeof(uint32_t),
         zcash_txn_context->branch_id_nonce,
         ZCASH_NONCE_SIZE);
  if (!core_verify_server_signature(
          grant, sizeof(grant), meta->consensus_branch_id_signature)) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // we now know the number of inputs and outputs
  // allocate memory for them in zcash_txn_context
  memcpy(&zcash_txn_context->metadata, meta, sizeof(zcash_sign_txn_metadata_t));
  zcash_txn_context->inputs =
      (zcash_txn_input_t *)malloc(sizeof(zcash_txn_input_t) * in_count);
  zcash_txn_context->outputs = (zcash_sign_txn_output_t *)malloc(
      sizeof(zcash_sign_txn_output_t) * out_count);
  zcash_txn_context->shielded_outputs =
      (zcash_sign_txn_shielded_output_t *)malloc(
          sizeof(zcash_sign_txn_shielded_output_t) * shielded_count);
  // in_count is non-zero here; a zero count may give NULL without failing.
  // Allocated parts are freed by zcash_sign_transaction() on exit.
  if (NULL == zcash_txn_context->inputs ||
      (0 < out_count && NULL == zcash_txn_context->outputs) ||
      (0 < shielded_count && NULL == zcash_txn_context->shielded_outputs)) {
    zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }
  send_response(ZCASH_SIGN_TXN_RESPONSE_META_ACCEPTED_TAG);
  return true;
}

static bool fetch_valid_input(zcash_query_t *query) {
  for (int idx = 0; idx < zcash_txn_context->metadata.input_count; idx++) {
    if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query, ZCASH_SIGN_TXN_REQUEST_INPUT_TAG)) {
      return false;
    }

    const zcash_sign_txn_input_t *txin = &query->sign_txn.input;
    // Currently, the device can spend only P2PKH inputs
    const btc_script_type_e type = zcash_get_script_type(
        txin->script_pub_key.bytes, txin->script_pub_key.size);
    if (SCRIPT_TYPE_P2PKH != type || ZCASH_MAX_MONEY < txin->value) {
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }

    // clone the input details into zcash_txn_context
    zcash_txn_input_t *input = &zcash_txn_context->inputs[idx];
    input->prev_output_index = txin->prev_output_index;
    input->address_index = txin->address_index;
    input->change_index = txin->change_index;
    input->value = txin->value;
    input->sequence = txin->sequence;
    input->script_pub_key.size = txin->script_pub_key.size;
    memcpy(input->prev_txn_hash, txin->prev_txn_hash, 32);
    memcpy(input->script_pub_key.bytes,
           txin->script_pub_key.bytes,
           input->script_pub_key.size);

    // send accepted response to indicate validation of input passed
    send_response(ZCASH_SIGN_TXN_RESPONSE_INPUT_ACCEPTED_TAG);
  }
  return true;
}

static bool fetch_valid_output(zcash_query_t *query) {
  // track if it is a zero valued transaction; all input is going into fee
  bool zero_value_transaction = true;
  // restrict multiple change outputs; it is wastage of fee for user; this is
  // a loose check as it is externally controlled
  bool change_detected = false;
  zcash_txn_context->change_output_idx = -1;

  for (int idx = 0; idx < zcash_txn_context->metadata.output_count; idx++) {
    if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query, ZCASH_SIGN_TXN_REQUEST_OUTPUT_TAG)) {
      return false;
    }

    const zcash_sign_txn_output_t *output = &query->sign_txn.output;
    memcpy(&zcash_txn_context->outputs[idx],
           output,
           sizeof(zcash_sign_txn_output_t));
    if (0 != output->value) {
      zero_value_transaction = false;
    }
    const btc_script_type_e type = zcash_get_script_type(
        output->script_pub_key.bytes, output->script_pub_key.size);
    if (SCRIPT_TYPE_NONSTANDARD == type || ZCASH_MAX_MONEY < output->value ||
        (true == change_detected && true == output->is_change)) {
      // ensure output type is standard & we support verification by user
      // ensure exactly one change address is present/declared
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }

    if (output->is_change) {
      // first change output declaration detected; store for quick access
      change_detected = true;
      zcash_txn_context->change_output_idx = idx;
    }
    // send accepted response to indicate validation of output passed
    send_response(ZCASH_SIGN_TXN_RESPONSE_OUTPUT_ACCEPTED_TAG);
  }
  if (true == zero_value_transaction &&
      0 == zcash_txn_context->metadata.shielded_output_count) {
    // do not allow zero valued transaction; all input is going into fee
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }
  return true;
}

static bool fetch_shielded_output(zcash_query_t *query) {
  for (int idx = 0; idx < zcash_txn_context->metadata.shielded_output_count;
       idx++) {
    if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query,
                             ZCASH_SIGN_TXN_REQUEST_SHIELDED_OUTPUT_TAG)) {
      return false;
    }

    const zcash_sign_txn_shielded_output_t *output =
        &query->sign_txn.shielded_output;
    bool duplicate_action = false;
    for (int prev = 0; prev < idx; prev++) {
      if (output->action_index ==
          zcash_txn_context->shielded_outputs[prev].action_index) {
        duplicate_action = true;
      }
    }
    if (0 == output->value || ZCASH_MAX_MONEY < output->value ||
        '\0' == output->address[0] || ZCASH_RSEED_SIZE != output->rseed.size ||
        ZCASH_MAX_IRONWOOD_ACTIONS <= output->action_index ||
        duplicate_action) {
      // a shielded output must move funds to a non-empty address and refer
      // to its own action in the bundle
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }
    memcpy(&zcash_txn_context->shielded_outputs[idx],
           output,
           sizeof(zcash_sign_txn_shielded_output_t));
    send_response(ZCASH_SIGN_TXN_RESPONSE_SHIELDED_OUTPUT_ACCEPTED_TAG);
  }
  return true;
}

static byte_stream_writer_status_e fetch_more_chunks(byte_stream_t *stream) {
  zcash_result_t response = init_zcash_result(ZCASH_RESULT_SIGN_TXN_TAG);
  // Send current chunk ack to host
  response.sign_txn.which_response =
      ZCASH_SIGN_TXN_RESPONSE_IRONWOOD_CHUNK_ACCEPTED_TAG;
  response.sign_txn.ironwood_chunk_accepted.has_chunk_ack = true;
  response.sign_txn.ironwood_chunk_accepted.chunk_ack.chunk_index =
      payload->chunk_index;
  zcash_send_result(&response);

  // Get new chunk
  if (!zcash_get_query(hoisted_query, ZCASH_QUERY_SIGN_TXN_TAG) ||
      !check_which_request(hoisted_query,
                           ZCASH_SIGN_TXN_REQUEST_IRONWOOD_CHUNK_TAG)) {
    chunk_fetch_failed = true;
    return BYTE_STREAM_WRITER_UNKNOWN_ERROR;
  }
  stream->offset = 0;
  stream->capacity = payload->chunk.size;

  if (stream->capacity == 0) {
    return BYTE_STREAM_WRITER_READING_OUT_OF_BOUNDS;
  }

  return BYTE_STREAM_WRITER_SUCCESS;
}

static bool fetch_ironwood_bundle(zcash_query_t *query) {
  if (ZCASH_TXN_V6 != zcash_txn_context->metadata.version) {
    // v5 has no shielded bundle
    return true;
  }

  if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
      !check_which_request(query, ZCASH_SIGN_TXN_REQUEST_IRONWOOD_CHUNK_TAG)) {
    return false;
  }

  if (false == query->sign_txn.ironwood_chunk.has_chunk_payload) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  payload = &(query->sign_txn.ironwood_chunk.chunk_payload);
  hoisted_query = query;
  chunk_fetch_failed = false;

  // Create byte stream
  byte_stream_t stream = {.offset = 0,
                          .capacity = payload->chunk.size,
                          .stream_pointer = (uint8_t *)&(payload->chunk.bytes),
                          .writer = fetch_more_chunks};

  uint32_t action_indices[ZCASH_MAX_SHIELDED_OUTPUTS] = {0};
  for (int idx = 0; idx < zcash_txn_context->metadata.shielded_output_count;
       idx++) {
    action_indices[idx] = zcash_txn_context->shielded_outputs[idx].action_index;
  }

  bool status = zcash_digest_ironwood_bundle(
      &stream,
      zcash_txn_context->metadata.ironwood_bundle_size,
      action_indices,
      zcash_txn_context->metadata.shielded_output_count,
      zcash_txn_context->actions,
      zcash_txn_context->digest_cache.ironwood,
      &zcash_txn_context->value_balance);

  // the bundle must end exactly with the last chunk
  if (0 != payload->remaining_size || stream.offset != stream.capacity) {
    status = false;
  }

  uint64_t shielded_value = 0;
  for (int idx = 0; idx < zcash_txn_context->metadata.shielded_output_count;
       idx++) {
    shielded_value += zcash_txn_context->shielded_outputs[idx].value;
  }

  // only outputs: value flows into the pool, a positive balance would spend
  // shielded notes; it must exactly match the declared shielded outputs
  int64_t value_balance = zcash_txn_context->value_balance;
  if (0 <= value_balance ||
      shielded_value != (uint64_t)0 - (uint64_t)value_balance) {
    status = false;
  }

  if (false == status) {
    // a failed chunk fetch already sent its error, or the host aborted
    if (false == chunk_fetch_failed) {
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    }
  } else {
    zcash_result_t response = init_zcash_result(ZCASH_RESULT_SIGN_TXN_TAG);
    // Send last chunk ack to host
    response.sign_txn.which_response =
        ZCASH_SIGN_TXN_RESPONSE_IRONWOOD_CHUNK_ACCEPTED_TAG;
    response.sign_txn.ironwood_chunk_accepted.has_chunk_ack = true;
    response.sign_txn.ironwood_chunk_accepted.chunk_ack.chunk_index =
        payload->chunk_index;
    zcash_send_result(&response);
  }

  payload = NULL;
  hoisted_query = NULL;
  chunk_fetch_failed = false;
  return status;
}

static bool verify_shielded_outputs() {
  if (0 == zcash_txn_context->metadata.shielded_output_count) {
    return true;
  }

  delay_scr_init(ui_text_processing, DELAY_SHORT);
  for (int idx = 0; idx < zcash_txn_context->metadata.shielded_output_count;
       idx++) {
    const zcash_sign_txn_shielded_output_t *output =
        &zcash_txn_context->shielded_outputs[idx];
    if (!zcash_verify_ironwood_output(output->address,
                                      output->value,
                                      output->rseed.bytes,
                                      &zcash_txn_context->actions[idx])) {
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }
  }
  return true;
}

static bool get_user_verification() {
  char title[30] = "";
  char value[100] = "";
  char address[100] = "";
  uint64_t total_input = 0;
  uint64_t total_output = 0;

  for (int idx = 0; idx < zcash_txn_context->metadata.output_count; idx++) {
    zcash_sign_txn_output_t *output = &zcash_txn_context->outputs[idx];
    zcash_sign_txn_output_script_pub_key_t *script = &output->script_pub_key;
    snprintf(title, sizeof(title), UI_TEXT_BTC_RECEIVER, (idx + 1));
    total_output += output->value;

    if (true == output->is_change) {
      // do not show the change outputs to user
      continue;
    }
    zcash_format_value(output->value, value, sizeof(value));
    int status = zcash_get_script_pub_address(
        script->bytes, script->size, address, sizeof(address));
    if (1 > status) {
      // send error status as value for unknown error
      zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, status);
      return false;
    }

    if (use_signature_verification) {
      if (!exchange_validate_stored_signature(address, sizeof(address))) {
        zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, status);
        return false;
      }
    }

    if (!core_scroll_page(title, address, zcash_send_error) ||
        !core_scroll_page(title, value, zcash_send_error)) {
      return false;
    }
  }

  for (int idx = 0; idx < zcash_txn_context->metadata.shielded_output_count;
       idx++) {
    zcash_sign_txn_shielded_output_t *output =
        &zcash_txn_context->shielded_outputs[idx];
    snprintf(title, sizeof(title), UI_TEXT_ZCASH_SHIELDED_RECEIVER, (idx + 1));
    total_output += output->value;
    zcash_format_value(output->value, value, sizeof(value));

    // the device shows this UA, so it must be the server-signed deposit address
    if (use_signature_verification) {
      if (!exchange_validate_stored_signature(output->address,
                                              sizeof(output->address))) {
        zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
        return false;
      }
    }

    if (!core_scroll_page(title, output->address, zcash_send_error) ||
        !core_scroll_page(title, value, zcash_send_error)) {
      return false;
    }
  }

  for (int idx = 0; idx < zcash_txn_context->metadata.input_count; idx++) {
    total_input += zcash_txn_context->inputs[idx].value;
  }

  if (total_input < total_output) {
    // The transaction is overspending
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // all the receivers are verified, check fee limit & show the fee
  // validate fee limit is not too high and acceptable to user
  uint64_t fee_in_zatoshi = total_input - total_output;
  if (ZCASH_FEE_WARN_THRESHOLD < fee_in_zatoshi &&
      !core_confirmation(ui_text_warning_txn_fee_too_high, zcash_send_error)) {
    return false;
  }

  zcash_format_value(fee_in_zatoshi, value, sizeof(value));
  if (!core_scroll_page(UI_TEXT_BTC_FEE, value, zcash_send_error)) {
    return false;
  }
  set_app_flow_status(ZCASH_SIGN_TXN_STATUS_VERIFY);
  return true;
}

static bool validate_change_address(const HDNode *acc_node) {
  bool status = false;
  if (zcash_txn_context->change_output_idx == -1) {
    // txn w/o change output should go through
    return true;
  }

  HDNode t_node = {0};
  int idx = zcash_txn_context->change_output_idx;
  const zcash_sign_txn_output_t *output = &zcash_txn_context->outputs[idx];
  if (false == output->has_changes_index || false == output->is_change) {
    return status;
  }

  memcpy(&t_node, acc_node, sizeof(HDNode));
  // the change index is hidden from the user: keep it non-hardened and
  // within reach of wallet scanning, or the change would look lost
  if (ZCASH_MAX_CHANGE_INDEX < output->changes_index ||
      !hdnode_private_ckd(&t_node, 1) ||
      !hdnode_private_ckd(&t_node, output->changes_index)) {
    memzero(&t_node, sizeof(HDNode));
    return status;
  }
  hdnode_fill_public_key(&t_node);
  status = zcash_check_script_address(output->script_pub_key.bytes,
                                      output->script_pub_key.size,
                                      t_node.public_key);
  memzero(&t_node, sizeof(HDNode));
  return status;
}

static bool sign_input(der_sig_t *signatures) {
  // ECDSA on secp256k1 (section 4.1.7, p.30) of the ZIP 244 signature digest
  // for SIGHASH_ALL, DER encoded per BIP-66 (section 7.12, p.155): Zcash
  // Protocol Spec v2026.9.1 [NU7] (see prototype)
  uint8_t buffer[64] = {0};
  uint8_t signature[64] = {0};
  HDNode node = {0};
  HDNode t_node = {0};
  bool status = false;

  // populate ZIP 244 digests shared by all the inputs
  zcash_init_digest_cache(zcash_txn_context);

  const uint32_t *hd_path = zcash_txn_context->init_info.derivation_path;
  const ecdsa_curve *curve = get_curve_by_name(SECP256K1_NAME)->params;
  if (!reconstruct_seed(
          zcash_txn_context->init_info.wallet_id, buffer, zcash_send_error)) {
    memzero(buffer, sizeof(buffer));
    return status;
  }

  set_app_flow_status(ZCASH_SIGN_TXN_STATUS_SEED_GENERATED);

  if (!derive_hdnode_from_path(
          hd_path, ZCASH_ACC_XPUB_DEPTH, SECP256K1_NAME, buffer, &node) ||
      false == validate_change_address(&node)) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    memzero(&node, sizeof(HDNode));
    memzero(buffer, sizeof(buffer));
    return status;
  }

  status = true;
  for (int idx = 0; idx < zcash_txn_context->metadata.input_count; idx++) {
    // generate the input digest and respective private key
    zcash_txn_input_t *input = &zcash_txn_context->inputs[idx];
    memcpy(&t_node, &node, sizeof(HDNode));
    if (!hdnode_private_ckd(&t_node, input->change_index) ||
        !hdnode_private_ckd(&t_node, input->address_index)) {
      status = false;
    } else {
      hdnode_fill_public_key(&t_node);
    }

    // the derived key must own the input being spent; verify the signature
    // before releasing it: with deterministic nonces, one faulty signature
    // next to a good one reveals the private key
    if (false == status ||
        !zcash_check_script_address(input->script_pub_key.bytes,
                                    input->script_pub_key.size,
                                    t_node.public_key) ||
        !zcash_digest_input(zcash_txn_context, idx, buffer) ||
        0 != ecdsa_sign_digest(
                 curve, t_node.private_key, buffer, signature, NULL, NULL) ||
        0 != ecdsa_verify_digest(curve, t_node.public_key, signature, buffer)) {
      memzero(signature, sizeof(signature));
      status = false;
    } else {
      signatures[idx].size = ecdsa_sig_to_der(signature, signatures[idx].bytes);
    }

    if (false == status || 0 == signatures[idx].size) {
      // early exit as signature could not be generated
      zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
      status = false;
      break;
    }
  }
  memzero(&node, sizeof(HDNode));
  memzero(&t_node, sizeof(HDNode));
  memzero(buffer, sizeof(buffer));
  memzero(signature, sizeof(signature));
  return status;
}

static bool send_signature(zcash_query_t *query, const der_sig_t *sigs) {
  zcash_result_t result = init_zcash_result(ZCASH_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = ZCASH_SIGN_TXN_RESPONSE_SIGNATURE_TAG;

  for (int idx = 0; idx < zcash_txn_context->metadata.input_count; idx++) {
    if (!zcash_get_query(query, ZCASH_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query, ZCASH_SIGN_TXN_REQUEST_SIGNATURE_TAG)) {
      return false;
    }
    uint32_t index = query->sign_txn.signature.index;
    if (zcash_txn_context->metadata.input_count <= index) {
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }
    memcpy(
        &result.sign_txn.signature.signature, &sigs[index], sizeof(der_sig_t));
    zcash_send_result(&result);
  }
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void zcash_sign_transaction(zcash_query_t *query) {
  zcash_txn_context =
      (zcash_txn_context_t *)malloc(sizeof(zcash_txn_context_t));
  if (NULL == zcash_txn_context) {
    zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    return;
  }
  memzero(zcash_txn_context, sizeof(zcash_txn_context_t));
  der_sig_t signatures[ZCASH_MAX_INPUTS] = {0};

  if (handle_initiate_query(query) && fetch_transaction_meta(query) &&
      fetch_valid_input(query) && fetch_valid_output(query) &&
      fetch_shielded_output(query) && fetch_ironwood_bundle(query) &&
      verify_shielded_outputs() && get_user_verification() &&
      sign_input(&signatures[0]) && send_signature(query, &signatures[0])) {
    exchange_app_complete_caq();
    delay_scr_init(ui_text_check_cysync, DELAY_TIME);
  }

  if (NULL != zcash_txn_context && NULL != zcash_txn_context->inputs) {
    free(zcash_txn_context->inputs);
  }
  if (NULL != zcash_txn_context && NULL != zcash_txn_context->outputs) {
    free(zcash_txn_context->outputs);
  }
  if (NULL != zcash_txn_context &&
      NULL != zcash_txn_context->shielded_outputs) {
    free(zcash_txn_context->shielded_outputs);
  }
  if (NULL != zcash_txn_context) {
    free(zcash_txn_context);
    zcash_txn_context = NULL;
  }
}
