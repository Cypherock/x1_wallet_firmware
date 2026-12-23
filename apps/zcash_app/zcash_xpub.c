/**
 * @file    zcash_xpub.c
 * @author  Cypherock X1 Team
 * @brief   Zcash account xpub export flow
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

#include "curves.h"
#include "flash_config.h"
#include "reconstruct_wallet_flow.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_screens.h"
#include "wallet_list.h"
#include "zcash_api.h"
#include "zcash_helpers.h"
#include "zcash_priv.h"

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
 * @brief Validates the derivation paths received in the request from host
 * @details The function validates each path in the request. If any invalid
 * path is detected, the function will send an error to the host and return
 * false.
 *
 * @param request Reference to an instance of zcash_get_xpubs_request_t
 * @return bool Indicating if the verification passed or failed
 * @retval true If all the derivation paths are valid
 * @retval false If any of the derivation paths are invalid
 */
static bool validate_request_data(const zcash_get_xpubs_request_t *request);

/**
 * @brief Generates xpubs for all the requested derivation paths
 * @details The function stops at the first failure and returns false.
 *
 * @param paths Reference to the list of account derivation paths
 * @param seed Reference to the wallet seed generated from X1 Card
 * @param xpubs Storage for the generated xpubs
 * @param count Number of derivation paths in the list
 *
 * @return bool Indicating if all the xpubs were generated
 */
static bool one_shot_xpub_generate(
    const zcash_get_xpub_derivation_path_t *paths,
    const uint8_t *seed,
    char xpubs[][XPUB_SIZE],
    pb_size_t count);

/**
 * @brief Sends the generated xpubs to the host in batches
 * @details The batch size is limited by the response size. The host requests
 * each next batch with ZCASH_GET_XPUBS_REQUEST_FETCH_NEXT_TAG.
 *
 * @param query Reference to an instance of zcash_query_t to store transient
 * requests from the host
 * @param xpub_list List of xpubs to be sent
 * @param count Number of xpubs in the list
 *
 * @return bool Indicating if all the xpubs were sent
 */
static bool send_xpubs(zcash_query_t *query,
                       const char xpub_list[][XPUB_SIZE],
                       pb_size_t count);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool check_which_request(const zcash_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->get_xpubs.which_request) {
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static bool validate_request_data(const zcash_get_xpubs_request_t *request) {
  bool status = true;

  if (0 == request->initiate.derivation_paths_count) {
    // request does not have any derivation paths, invalid request
    zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                     ERROR_DATA_FLOW_INVALID_DATA);
    status = false;
  }

  const zcash_get_xpub_derivation_path_t *path = NULL;
  pb_size_t count = request->initiate.derivation_paths_count;
  for (pb_size_t index = 0; index < count; index++) {
    path = &request->initiate.derivation_paths[index];
    if (ZCASH_ACC_XPUB_DEPTH != path->path_count ||
        !zcash_derivation_path_guard(path->path, path->path_count)) {
      zcash_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                       ERROR_DATA_FLOW_INVALID_DATA);
      status = false;
      break;
    }
  }
  return status;
}

static bool one_shot_xpub_generate(
    const zcash_get_xpub_derivation_path_t *paths,
    const uint8_t *seed,
    char xpubs[][XPUB_SIZE],
    pb_size_t count) {
  for (pb_size_t index = 0; index < count; index++) {
    const zcash_get_xpub_derivation_path_t *path = &paths[index];
    if (!zcash_generate_xpub(path->path,
                             path->path_count,
                             SECP256K1_NAME,
                             seed,
                             ZCASH_XPUB_VER,
                             xpubs[index])) {
      return false;
    }
  }
  return true;
}

static bool send_xpubs(zcash_query_t *query,
                       const char xpub_list[][XPUB_SIZE],
                       pb_size_t count) {
  zcash_result_t response = init_zcash_result(ZCASH_RESULT_GET_XPUBS_TAG);
  zcash_get_xpubs_result_response_t *result = &response.get_xpubs.result;
  size_t batch_limit = sizeof(response.get_xpubs.result.xpubs) / XPUB_SIZE;
  size_t remaining = count;

  response.get_xpubs.which_response = ZCASH_GET_XPUBS_RESPONSE_RESULT_TAG;
  while (true) {
    // send response as batched list of xpubs
    size_t batch_size = CY_MIN(batch_limit, remaining);
    result->xpubs_count = batch_size;
    memcpy(
        result->xpubs, &xpub_list[count - remaining], batch_size * XPUB_SIZE);
    zcash_send_result(&response);
    remaining -= batch_size;
    if (0 == remaining) {
      break;
    }

    if (!zcash_get_query(query, ZCASH_QUERY_GET_XPUBS_TAG) ||
        !check_which_request(query, ZCASH_GET_XPUBS_REQUEST_FETCH_NEXT_TAG)) {
      return false;
    }
  }
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void zcash_get_xpub(zcash_query_t *query) {
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";
  uint8_t seed[64] = {0};
  const zcash_get_xpubs_intiate_request_t *init_req =
      &query->get_xpubs.initiate;
  char xpub_list[sizeof(init_req->derivation_paths) /
                 sizeof(zcash_get_xpub_derivation_path_t)][XPUB_SIZE] = {0};

  if (!check_which_request(query, ZCASH_GET_XPUBS_REQUEST_INITIATE_TAG) ||
      !validate_request_data(&query->get_xpubs) ||
      !get_wallet_name_by_id(
          init_req->wallet_id, (uint8_t *)wallet_name, zcash_send_error)) {
    return;
  }

  snprintf(
      msg, sizeof(msg), UI_TEXT_ADD_ACCOUNT_PROMPT, ZCASH_NAME, wallet_name);
  // Take user consent to export xpub for the wallet
  if (!core_confirmation(msg, zcash_send_error)) {
    return;
  }

  set_app_flow_status(ZCASH_GET_XPUBS_STATUS_CONFIRM);

  if (!reconstruct_seed(init_req->wallet_id, &seed[0], zcash_send_error)) {
    memzero(seed, sizeof(seed));
    return;
  }

  set_app_flow_status(ZCASH_GET_XPUBS_STATUS_SEED_GENERATED);
  delay_scr_init(ui_text_processing, DELAY_SHORT);
  bool status = one_shot_xpub_generate(init_req->derivation_paths,
                                       seed,
                                       xpub_list,
                                       init_req->derivation_paths_count);
  memzero(seed, sizeof(seed));
  if (true == status) {
    status = send_xpubs(query, xpub_list, init_req->derivation_paths_count);
  } else {
    // send unknown error; do not know failure reason
    zcash_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
  }

  if (status) {
    delay_scr_init(ui_text_check_cysync_app, DELAY_TIME);
  }

  return;
}
