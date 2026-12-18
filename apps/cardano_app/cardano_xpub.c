/**
 * @file    cardano_xpub.c
 * @author  Cypherock X1 Team
 * @brief   Cardano account xpub export
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD <br/> You may obtain a copy
 *of license at <a href="https://mitcc.org/"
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
#include <string.h>

#include "bip32.h"
#include "cardano/core.pb.h"
#include "cardano/get_account_xpubs.pb.h"
#include "cardano_api.h"
#include "cardano_context.h"
#include "cardano_helpers.h"
#include "cardano_priv.h"
#include "coin_utils.h"
#include "constant_texts.h"
#include "memzero.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_delay.h"
#include "utils.h"
#include "wallet_list.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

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
 * fails, then it will send an error to the host cardano app and return false.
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
 * @brief Validates the derivation paths and the derivation scheme of the
 * initiate request.
 * @details Sends an error to the host when the request is invalid.
 *
 * @param req Reference to the initiate request received from the host
 *
 * @return bool Indicating if the request is valid
 */
static bool validate_request(
    const cardano_get_account_xpubs_intiate_request_t *req)
    __attribute__((warn_unused_result));

/**
 * @brief Derives the account xpub (public key and chain code) of every path
 * @details The account level of CIP-1852
 * (https://cips.cardano.org/cip/CIP-1852). Its 64 bytes are what CIP-5 encodes
 * as acct_xvk (https://cips.cardano.org/cip/CIP-0005), from which the host
 * derives the non-hardened children with BIP32-Ed25519
 * (https://input-output-hk.github.io/adrestia/static/Ed25519_BIP.pdf).
 *
 * @param paths The account derivation paths
 * @param secret The root secret of the wallet for the requested scheme
 * @param xpubs Output list of xpubs, one per path
 * @param count Number of paths
 *
 * @return bool Indicating if every xpub was derived
 */
static bool fill_xpubs(const cardano_get_account_xpubs_derivation_path_t *paths,
                       const uint8_t *secret,
                       cardano_account_xpub_t *xpubs,
                       pb_size_t count) __attribute__((warn_unused_result));

/**
 * @brief Sends the xpubs to the host in batches.
 * @details Every batch after the first is sent on a fetch next request.
 *
 * @param query Reference to the query buffer, reused for fetch next requests
 * @param xpubs The xpubs to send
 * @param count Number of xpubs
 *
 * @return bool Indicating if every batch was sent
 */
static bool send_xpubs(cardano_query_t *query,
                       const cardano_account_xpub_t *xpubs,
                       pb_size_t count) __attribute__((warn_unused_result));

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool check_which_request(const cardano_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->get_account_xpubs.which_request) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static bool validate_request(
    const cardano_get_account_xpubs_intiate_request_t *req) {
  bool status = 0 < req->derivation_paths_count &&
                cardano_derivation_scheme_guard(req->derivation_scheme);

  for (pb_size_t index = 0; status && index < req->derivation_paths_count;
       index++) {
    const cardano_get_account_xpubs_derivation_path_t *path =
        &req->derivation_paths[index];
    status = cardano_account_path_guard(path->path, path->path_count);
  }

  if (!status) {
    cardano_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
  }

  return status;
}

static bool fill_xpubs(const cardano_get_account_xpubs_derivation_path_t *paths,
                       const uint8_t *secret,
                       cardano_account_xpub_t *xpubs,
                       pb_size_t count) {
  HDNode node = {0};
  bool status = true;

  for (pb_size_t index = 0; status && index < count; index++) {
    status = derive_hdnode_from_path_cardano(
        paths[index].path, paths[index].path_count, secret, &node);
    if (status) {
      // skip the header byte of the public key
      memcpy(xpubs[index].public_key,
             node.public_key + 1,
             CARDANO_PUBLIC_KEY_SIZE);
      memcpy(xpubs[index].chain_code, node.chain_code, CARDANO_CHAIN_CODE_SIZE);
    }
    memzero(&node, sizeof(node));
  }

  return status;
}

static bool send_xpubs(cardano_query_t *query,
                       const cardano_account_xpub_t *xpubs,
                       pb_size_t count) {
  cardano_result_t response =
      init_cardano_result(CARDANO_RESULT_GET_ACCOUNT_XPUBS_TAG);
  cardano_get_account_xpubs_result_response_t *result =
      &response.get_account_xpubs.result;
  const size_t batch_limit = sizeof(result->xpubs) / sizeof(result->xpubs[0]);
  size_t remaining = count;

  response.get_account_xpubs.which_response =
      CARDANO_GET_ACCOUNT_XPUBS_RESPONSE_RESULT_TAG;

  for (;;) {
    const size_t batch_size = CY_MIN(batch_limit, remaining);
    result->xpubs_count = batch_size;
    memcpy(result->xpubs,
           &xpubs[count - remaining],
           batch_size * sizeof(cardano_account_xpub_t));

    cardano_send_result(&response);
    remaining -= batch_size;
    if (0 == remaining) {
      break;
    }

    if (!cardano_get_query(query, CARDANO_QUERY_GET_ACCOUNT_XPUBS_TAG) ||
        !check_which_request(
            query, CARDANO_GET_ACCOUNT_XPUBS_REQUEST_FETCH_NEXT_TAG)) {
      return false;
    }
  }

  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void cardano_get_account_xpubs(cardano_query_t *query) {
  const cardano_get_account_xpubs_intiate_request_t *init_req =
      &query->get_account_xpubs.initiate;
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";

  if (!check_which_request(query,
                           CARDANO_GET_ACCOUNT_XPUBS_REQUEST_INITIATE_TAG) ||
      !validate_request(init_req) ||
      !get_wallet_name_by_id(
          init_req->wallet_id, (uint8_t *)wallet_name, cardano_send_error)) {
    return;
  }

  int ignored = snprintf(
      msg, sizeof(msg), UI_TEXT_ADD_ACCOUNT_PROMPT, CARDANO_NAME, wallet_name);
  (void)ignored;
  if (!core_scroll_page(NULL, msg, cardano_send_error)) {
    return;
  }

  set_app_flow_status(CARDANO_GET_ACCOUNT_XPUBS_STATUS_CONFIRM);

  uint8_t secret[CARDANO_SECRET_LENGTH] = {0};
  if (!cardano_reconstruct_secret(
          init_req->wallet_id, init_req->derivation_scheme, secret)) {
    return;
  }

  set_app_flow_status(CARDANO_GET_ACCOUNT_XPUBS_STATUS_SEED_GENERATED);
  delay_scr_init(ui_text_processing, DELAY_SHORT);

  // the request is overwritten by fetch next requests, keep the count
  const pb_size_t count = init_req->derivation_paths_count;
  cardano_account_xpub_t xpubs[sizeof(init_req->derivation_paths) /
                               sizeof(init_req->derivation_paths[0])] = {0};

  bool status = fill_xpubs(init_req->derivation_paths, secret, xpubs, count);
  memzero(secret, sizeof(secret));

  if (!status) {
    cardano_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return;
  }

  if (send_xpubs(query, xpubs, count)) {
    delay_scr_init(ui_text_check_cysync_app, DELAY_TIME);
  }
}
