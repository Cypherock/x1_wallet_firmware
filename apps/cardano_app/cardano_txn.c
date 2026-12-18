/**
 * @file    cardano_txn.c
 * @author  Cypherock X1 Team
 * @brief   Implementations related to cardano transactions
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2026 by HODL TECH PTE LTD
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

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bip32.h"
#include "blake2b.h"
#include "cardano/core.pb.h"
#include "cardano/sign_txn.pb.h"
#include "cardano_api.h"
#include "cardano_context.h"
#include "cardano_helpers.h"
#include "cardano_priv.h"
#include "cardano_txn_parser.h"
#include "coin_utils.h"
#include "common.pb.h"
#include "composable_app_queue.h"
#include "constant_texts.h"
#include "ed25519.h"
#include "error.pb.h"
#include "exchange_main.h"
#include "memzero.h"
#include "reconstruct_wallet_flow.h"
#include "segwit_addr.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_delay.h"
#include "wallet.h"
#include "wallet_list.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

cardano_txn_context_t *cardano_txn_context = NULL;

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Checks if the provided query contains expected request.
 * @details The function performs the check on the request type and if the check
 * fails, then it will send an error to the host bitcoin app and return false.
 *
 * @param query Reference to an instance of cardano_query_t containing query
 * received from host app
 * @param which_request The expected request type enum
 *
 * @return bool Indicating if the check succeeded or failed
 * @retval true If the query contains the expected request
 * @retval false If the query does not contain the expected request
 */
static bool check_which_request(const cardano_query_t *query,
                                pb_size_t which_request)
    __attribute__((warn_unused_result));

/**
 * @brief Validates the derivation path received in the request from host
 * @details The function validates the provided account derivation path in the
 * request. If invalid path is detected, the function will send an error to the
 * host and return false.
 *
 * @param request Reference to an instance of canton_sign_txn_request_t
 * @return bool Indicating if the verification passed or failed
 * @retval true If all the derivation path entries are valid
 * @retval false If any of the derivation path entries are invalid
 */
static bool validate_request_data(const cardano_sign_txn_request_t *request);

/**
 * @brief The function prepares and sends empty responses
 *
 * @param which_response Constant value for the response type to be sent
 */
static void send_response(const pb_size_t which_response);

/**
 * @brief Takes already received and decoded query for the user confirmation.
 * @details The function will verify if the query contains the CARDANO_SIGN_TXN
 * type of request. Additionally, the wallet-id is validated for sanity and the
 * derivation path for the account is also validated. After the validations,
 * user is prompted about the action for confirmation. The function returns true
 * indicating all the validation and user confirmation was a success. The
 * function also duplicates the data from query into the cardano_txn_context for
 * further processing.
 *
 * @param query Constant reference to the decoded query received from the host
 *
 * @return bool Indicating if the function actions succeeded or failed
 * @retval true If all the validation and user confirmation was positive
 * @retval false If any of the validation or user confirmation was negative
 */
static bool handle_initiate_query(const cardano_query_t *query)
    __attribute__((warn_unused_result));

/**
 * @brief Marks the change output declared in the initiate request
 * @details The output has to exist, be a base address and not be the only
 * output: the user has to see at least one recipient.
 *
 * @return bool Indicating if the change output is acceptable
 */
static bool mark_change_output(void) __attribute__((warn_unused_result));

/**
 * @brief Checks that the change output pays the account's own address
 * @details Derives the payment key at the change path and the account's stake
 * key, and compares the resulting base address with the change output.
 *
 * @param[in] secret Cardano root secret to derive keys from
 * @return bool Indicating if the change output belongs to the account
 */
static bool verify_change_output(const uint8_t *secret)
    __attribute__((warn_unused_result));

/**
 * @brief Fetches complete raw transaction to be signed for verification
 * @details The function will try to fetch the transaction by referring to the
 * declared size in cardano_txn_context. The function will store complete
 * transaction into cardano_txn_context.transaction.
 *
 * @param query Reference to an instance of cardano_query_t for storing the
 * transient transaction chunks.
 *
 * @return bool Indicating if the whole transaction received and verified
 * @retval true If all the transaction was fetched and verified
 * @retval false If the transaction failed verification or wasn't fetched
 */
static bool fetch_valid_transaction(cardano_query_t *query)
    __attribute__((warn_unused_result));

/**
 * @brief Aggregates user consent for the transaction info
 * @details The function decodes the receiver address along with the
 * corresponding transfer value in TRX.
 *
 *
 * @return bool Indicating if the user confirmed the transaction
 * @retval true If user confirmed the receiver address along with
 * the corresponding value.
 * @retval false Immediate return if any of the confirmation is disapproved
 */
static bool get_user_verification() __attribute__((warn_unused_result));

/**
 * @brief Fetches the root secret for generating public and private key
 * @details The function internally calls wallet reconstruction sub-flow and
 * makes the root secret with the derivation scheme of the request.
 *
 * @param query Reference to an instance of cardano_query_t to store transient
 * request from the host
 * @param secret_out Cardano root secret for the requested derivation scheme
 * @return bool Indicating if the secret was generated
 * @retval true If the secret is generated without any error
 * @retval false If the secret failed to generate
 */
static bool fetch_secret(cardano_query_t *query, uint8_t *secret_out)
    __attribute__((warn_unused_result));

/**
 * @brief Checks the signing key paths of the initiate request
 * @details Every path has to pass cardano_signing_path_guard, all paths have to
 * use the same account and no path may be repeated.
 *
 * @param[in] request The initiate request received from the host
 * @return bool Indicating whether the paths are valid
 */
static bool validate_signing_paths(
    const cardano_sign_txn_initiate_request_t *request)
    __attribute__((warn_unused_result));

/**
 * @brief Signs the transaction hash once per requested path
 * @details The signatures are stored in cardano_txn_context so the root secret
 * can be cleared before any of them is sent to the host.
 *
 * @param[in] secret Cardano root secret to derive keys from
 * @return bool Indicating whether derivation and signing was successful or not
 */
static bool sign_txn(const uint8_t *secret) __attribute__((warn_unused_result));

/**
 * @brief Sends the signatures to the host, one per signature request
 * @details The signatures are sent in the order of the requested paths.
 *
 * @param query Reference to an instance of cardano_query_t to store transient
 * request from the host
 * @return bool Indicating if every signature is sent to the host
 * @retval true If all signatures were sent to host successfully
 * @retval false If the host responded with unknown/wrong query
 */
static bool send_signatures(cardano_query_t *query)
    __attribute__((warn_unused_result));

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

bool use_signature_verification = false;

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool check_which_request(const cardano_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->sign_txn.which_request) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static bool validate_signing_paths(
    const cardano_sign_txn_initiate_request_t *request) {
  const pb_size_t count = request->derivation_paths_count;
  if (0 == count || CARDANO_MAX_SIGNING_KEYS < count) {
    return false;
  }

  const uint32_t account =
      request->derivation_paths[0].path[CARDANO_ACCOUNT_INDEX_POS];

  for (pb_size_t index = 0; index < count; index++) {
    const cardano_sign_txn_derivation_path_t *path =
        &request->derivation_paths[index];

    if (!cardano_signing_path_guard(path->path, path->path_count) ||
        account != path->path[CARDANO_ACCOUNT_INDEX_POS]) {
      return false;
    }

    for (pb_size_t other = 0; other < index; other++) {
      if (0 == memcmp(path->path,
                      request->derivation_paths[other].path,
                      sizeof(path->path))) {
        return false;
      }
    }
  }

  return true;
}

static bool validate_request_data(const cardano_sign_txn_request_t *request) {
  bool status = true;

  if (!cardano_derivation_scheme_guard(request->initiate.derivation_scheme)) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  if (!validate_signing_paths(&request->initiate)) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  /* the change has to go to the account that signs */
  const cardano_sign_txn_change_output_t *change = &request->initiate.change;
  if (request->initiate.has_change &&
      (!cardano_signing_path_guard(change->path, change->path_count) ||
       request->initiate.derivation_paths[0].path[CARDANO_ACCOUNT_INDEX_POS] !=
           change->path[CARDANO_ACCOUNT_INDEX_POS])) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    return false;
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
  cardano_result_t result = init_cardano_result(CARDANO_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = which_response;
  cardano_send_result(&result);
}

static bool handle_initiate_query(const cardano_query_t *query) {
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";

  /*
   * TODO: handle wallet search failure conditions like wallet not found, locked
   * wallet.
   */
  if (!check_which_request(query, CARDANO_SIGN_TXN_REQUEST_INITIATE_TAG) ||
      !validate_request_data(&query->sign_txn) ||
      !get_wallet_name_by_id(query->sign_txn.initiate.wallet_id,
                             (uint8_t *)wallet_name,
                             cardano_send_error)) {
    return false;
  }

  (void)snprintf(
      msg, sizeof(msg), UI_TEXT_SIGN_TXN_PROMPT, CARDANO_NAME, wallet_name);

  /* take user consent */
  if (!core_confirmation(msg, cardano_send_error)) {
    return false;
  }

  set_app_flow_status(CARDANO_SIGN_TXN_STATUS_CONFIRM);
  memcpy(&cardano_txn_context->init_info,
         &query->sign_txn.initiate,
         sizeof(cardano_sign_txn_initiate_request_t));

  send_response(CARDANO_SIGN_TXN_RESPONSE_CONFIRMATION_TAG);

  /* show processing screen for a short duration */
  delay_scr_init(ui_text_processing, DELAY_SHORT);
  return true;
}

static bool fetch_valid_transaction(cardano_query_t *query) {
  uint32_t total_txn_size = cardano_txn_context->init_info.transaction_size;
  const cardano_sign_txn_data_t *txn_data = &query->sign_txn.txn_data;
  const common_chunk_payload_t *payload = &txn_data->chunk_payload;
  const common_chunk_payload_chunk_t *chunk = &txn_data->chunk_payload.chunk;

  uint32_t read_size = 0;
  cardano_result_t response = init_cardano_result(CARDANO_RESULT_SIGN_TXN_TAG);

  /* no valid transaction is larger, and the size comes from the host */
  if (0 == total_txn_size || CARDANO_MAX_TXN_SIZE < total_txn_size) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  /* allocate mem for storing entire trnsaction */
  cardano_txn_context->transaction = (uint8_t *)malloc(total_txn_size);
  if (NULL == cardano_txn_context->transaction) {
    cardano_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return false;
  }

  for (;;) {
    /* invalid request? */
    if (!cardano_get_query(query, CARDANO_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query, CARDANO_SIGN_TXN_REQUEST_TXN_DATA_TAG)) {
      return false;
    }

    /* data probably got corrupt */
    if (!txn_data->has_chunk_payload ||
        payload->chunk_index >= payload->total_chunks ||
        read_size + payload->chunk.size > total_txn_size) {
      cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                         ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }

    /* copy to internal buffer */
    memcpy(&cardano_txn_context->transaction[read_size],
           chunk->bytes,
           chunk->size);
    read_size += chunk->size;

    /* send ack */
    response.sign_txn.which_response =
        CARDANO_SIGN_TXN_RESPONSE_DATA_ACCEPTED_TAG;
    response.sign_txn.data_accepted.has_chunk_ack = true;
    response.sign_txn.data_accepted.chunk_ack.chunk_index =
        payload->chunk_index;
    cardano_send_result(&response);

    /* reached the end of payload */
    if (0 == payload->remaining_size ||
        payload->chunk_index + 1 == payload->total_chunks) {
      break;
    }
  }

  /* if read size is not total size, data probably got corrupt */
  if (read_size != total_txn_size) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);

    return false;
  }

  if (!cardano_parse_txn_body(cardano_txn_context->transaction,
                              total_txn_size,
                              &cardano_txn_context->parsed_txn) ||
      !mark_change_output()) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  /* the transaction id, blake2b-256 of the body, which is what gets signed
   * (transaction_id = hash32):
   * https://github.com/IntersectMBO/cardano-ledger/blob/9ef91412eec246062fa811513bc7e3f5d472c0fb/eras/conway/impl/cddl/data/conway.cddl#L134
   */
  blake2b(cardano_txn_context->transaction,
          total_txn_size,
          cardano_txn_context->transaction_hash,
          CARDANO_HASHED_TXN_SIZE);

  return true;
}

static bool mark_change_output(void) {
  const cardano_sign_txn_initiate_request_t *init_info =
      &cardano_txn_context->init_info;
  cardano_parsed_info *parsed = &cardano_txn_context->parsed_txn;

  if (!init_info->has_change) {
    return true;
  }

  const uint32_t index = init_info->change.output_index;
  if (parsed->outputs_count <= index || 2 > parsed->outputs_count) {
    return false;
  }

  cardano_output *output = &parsed->outputs[index];
  /* only a key based base address can be the account's own */
  if (CARDANO_BASE_ADDR_SIZE != output->raw_addr_len ||
      0 != (output->raw_addr[0] >> 4)) {
    return false;
  }

  output->is_change = true;
  return true;
}

static bool verify_change_output(const uint8_t *secret) {
  const cardano_sign_txn_initiate_request_t *init_info =
      &cardano_txn_context->init_info;

  if (!init_info->has_change) {
    return true;
  }

  const cardano_sign_txn_change_output_t *change = &init_info->change;
  const cardano_output *output =
      &cardano_txn_context->parsed_txn.outputs[change->output_index];

  /* the stake key of the same account, m/1852'/1815'/account'/2/0, makes the
   * change a base address of the account (CIP-1852 roles, CIP-19 type 0):
   * https://cips.cardano.org/cip/CIP-1852 */
  uint32_t stake_path[CARDANO_IMPLICIT_ACCOUNT_DEPTH] = {0};
  memcpy(stake_path, change->path, sizeof(stake_path));
  stake_path[CARDANO_CHANGE_INDEX_POS] = CARDANO_CHANGE_INDEX_STAKE;
  stake_path[CARDANO_WALLET_INDEX_POS] = 0;

  HDNode payment_node = {0};
  HDNode stake_node = {0};
  uint8_t address[CARDANO_PAYMENT_ADDR_LENGTH] = {0};

  bool status =
      derive_hdnode_from_path_cardano(
          change->path, change->path_count, secret, &payment_node) &&
      derive_hdnode_from_path_cardano(
          stake_path, CARDANO_IMPLICIT_ACCOUNT_DEPTH, secret, &stake_node) &&
      get_payment_addr(
          stake_node.public_key + 1, payment_node.public_key + 1, address) &&
      0 == strncmp((const char *)address,
                   (const char *)output->receiver_addr,
                   sizeof(address));

  memzero(&payment_node, sizeof(payment_node));
  memzero(&stake_node, sizeof(stake_node));
  return status;
}

static bool get_user_verification() {
  /* verify amount, addr for each receipt */
  char to_address[CARDANO_PAYMENT_ADDR_LENGTH + 1] = {0};
  memzero(to_address, sizeof(to_address));

  char display[100] = {'\0'};

  int recipient = 0;
  for (size_t output_i = 0;
       output_i < cardano_txn_context->parsed_txn.outputs_count;
       output_i++) {
    /* the change is checked against the account's keys before signing */
    if (cardano_txn_context->parsed_txn.outputs[output_i].is_change) {
      continue;
    }
    recipient++;

    memcpy(to_address,
           cardano_txn_context->parsed_txn.outputs[output_i].receiver_addr,
           CARDANO_PAYMENT_ADDR_LENGTH);

    /* exchange address verification */
    if (use_signature_verification) {
      if (!exchange_validate_stored_signature(to_address, sizeof(to_address))) {
        return false;
      }
    }

    char title[30] = {0};
    (void)snprintf(
        title, sizeof(title), "%s #%d", ui_text_verify_address, recipient);
    if (!core_scroll_page(title, to_address, cardano_send_error)) {
      return false;
    }

    char amount_string[30] = {'\0'};
    double amount_ada = ada_from_lovelace(
        cardano_txn_context->parsed_txn.outputs[output_i].receive_amount);
    (void)snprintf(amount_string, sizeof(amount_string), "%.6f", amount_ada);

    (void)snprintf(display,
                   sizeof(display),
                   "Verify amount #%d\n%s\n%s",
                   recipient,
                   amount_string,
                   CARDANO_LUNIT);

    if (!core_confirmation(display, cardano_send_error)) {
      return false;
    }
  }

  /* verify fees */
  char fees_string[30] = {0};
  double fees_ada = ada_from_lovelace(cardano_txn_context->parsed_txn.fees);
  memzero(display, sizeof(display));
  (void)snprintf(fees_string, sizeof(fees_string), "%.6f", fees_ada);
  (void)snprintf(display, sizeof(display), "Verify fees\n%s", fees_string);

  if (!core_confirmation(display, cardano_send_error)) {
    return false;
  }

  set_app_flow_status(CARDANO_SIGN_TXN_STATUS_VERIFY);
  return true;
}

static bool fetch_secret(cardano_query_t *query, uint8_t *secret_out) {
  if (!cardano_get_query(query, CARDANO_QUERY_SIGN_TXN_TAG)) {
    return false;
  }

  if (!cardano_reconstruct_secret(
          cardano_txn_context->init_info.wallet_id,
          cardano_txn_context->init_info.derivation_scheme,
          secret_out)) {
    return false;
  }

  set_app_flow_status(CARDANO_SIGN_TXN_STATUS_SEED_GENERATED);
  return true;
}

static bool sign_txn(const uint8_t *secret) {
  const cardano_sign_txn_initiate_request_t *init_info =
      &cardano_txn_context->init_info;
  HDNode hdnode = {0};

  for (pb_size_t index = 0; index < init_info->derivation_paths_count;
       index++) {
    const cardano_sign_txn_derivation_path_t *path =
        &init_info->derivation_paths[index];

    /* derive keys */
    if (!derive_hdnode_from_path_cardano(
            path->path, path->path_count, secret, &hdnode)) {
      memzero(&hdnode, sizeof(hdnode));
      return false;
    }

    /* sign: each signature becomes a vkeywitness [vkey, signature] of the
     * transaction id:
     * https://github.com/IntersectMBO/cardano-ledger/blob/9ef91412eec246062fa811513bc7e3f5d472c0fb/eras/conway/impl/cddl/data/conway.cddl#L773
     */
    ed25519_sign_ext(cardano_txn_context->transaction_hash,
                     CARDANO_HASHED_TXN_SIZE,
                     hdnode.private_key,
                     hdnode.private_key_extension,
                     hdnode.public_key + 1,
                     cardano_txn_context->signatures[index]);
    memzero(&hdnode, sizeof(hdnode));
  }

  return true;
}

static bool send_signatures(cardano_query_t *query) {
  const pb_size_t count = cardano_txn_context->init_info.derivation_paths_count;

  for (pb_size_t index = 0; index < count; index++) {
    /* verify request from host */
    if (!cardano_get_query(query, CARDANO_QUERY_SIGN_TXN_TAG) ||
        !check_which_request(query, CARDANO_SIGN_TXN_REQUEST_SIGNATURE_TAG)) {
      return false;
    }

    cardano_result_t result = init_cardano_result(CARDANO_RESULT_SIGN_TXN_TAG);
    result.sign_txn.which_response = CARDANO_SIGN_TXN_RESPONSE_SIGNATURE_TAG;
    memcpy(result.sign_txn.signature.signature,
           cardano_txn_context->signatures[index],
           CARDANO_SIGNATURE_SIZE);

    cardano_send_result(&result);
  }

  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void cardano_sign_transaction(cardano_query_t *query) {
  cardano_txn_context =
      (cardano_txn_context_t *)malloc(sizeof(cardano_txn_context_t));
  if (NULL == cardano_txn_context) {
    cardano_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return;
  }
  memzero(cardano_txn_context, sizeof(cardano_txn_context_t));

  uint8_t secret[CARDANO_SECRET_LENGTH] = {0};

  if (handle_initiate_query(query) && fetch_valid_transaction(query) &&
      get_user_verification() && fetch_secret(query, secret)) {
    /* the change was not shown, so it has to be ours before anything is
     * signed */
    const bool is_change_valid = verify_change_output(secret);
    const bool signed_txn = is_change_valid && sign_txn(secret);
    /* no need for the secret while the host collects the signatures */
    memzero(secret, sizeof(secret));

    if (!is_change_valid) {
      cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                         ERROR_DATA_FLOW_INVALID_DATA);
    } else if (!signed_txn) {
      cardano_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    } else if (send_signatures(query)) {
      delay_scr_init(ui_text_check_cysync, DELAY_TIME);
    }
  }
  memzero(secret, sizeof(secret));

  if (NULL != cardano_txn_context->transaction) {
    free(cardano_txn_context->transaction);
    cardano_txn_context->transaction = NULL;
  }

  if (NULL != cardano_txn_context) {
    free(cardano_txn_context);
    cardano_txn_context = NULL;
  }
}
