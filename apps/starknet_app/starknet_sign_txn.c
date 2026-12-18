/**
 * @file    starknet_txn.c
 * @author  Cypherock X1 Team
 * @brief   Source file to handle transaction signing logic for Starknet
 *protocol
 *
 * @copyright Copyright (c) 2023 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2023 by HODL TECH PTE LTD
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

#include <string.h>

#include "bignum.h"
#include "composable_app_queue.h"
#include "ecdsa.h"
#include "exchange_main.h"
#include "mini-gmp-helpers.h"
#include "mini-gmp.h"
#include "mpz_ecdsa.h"
#include "rand.h"
#include "reconstruct_wallet_flow.h"
#include "rfc6979.h"
#include "starknet_api.h"
#include "starknet_context.h"
#include "starknet_crypto.h"
#include "starknet_helpers.h"
#include "starknet_poseidon.h"
#include "starknet_priv.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_screens.h"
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
 * fails, then it will send an error to the host bitcoin app and return false.
 *
 * @param query Reference to an instance of starknet_query_t containing query
 * received from host app
 * @param which_request The expected request type enum
 *
 * @return bool Indicating if the check succeeded or failed
 * @retval true If the query contains the expected request
 * @retval false If the query does not contain the expected request
 */
static bool check_which_request(const starknet_query_t *query,
                                pb_size_t which_request);

/**
 * @brief The function prepares and sends empty responses
 *
 * @param which_response Constant value for the response type to be sent
 */
static void send_response(const pb_size_t which_response);

/**
 * @brief Validates the derivation path received in the request from host
 * @details The function validates the provided account derivation path in the
 * request. If invalid path is detected, the function will send an error to the
 * host and return false.
 *
 * @param request Reference to an instance of starknet_sign_txn_request_t
 * @return bool Indicating if the verification passed or failed
 * @retval true If all the derivation path entries are valid
 * @retval false If any of the derivation path entries are invalid
 */
static bool validate_request_data(const starknet_sign_txn_request_t *request);

/**
 * @brief Takes already received and decoded query for the user confirmation.
 * @details The function will verify if the query contains the
 * STARKNET_SIGN_TXN_REQUEST_INITIATE_TAG type of request. Additionally, the
 * wallet-id is validated for sanity and the derivation path for the account is
 * also validated. After the validations, user is prompted about the action for
 * confirmation. The function returns true indicating all the validation and
 * user confirmation was a success. The function also duplicates the data from
 * query into the starknet_txn_context  for further processing.
 *
 * @param query Constant reference to the decoded query received from the host
 *
 * @return bool Indicating if the function actions succeeded or failed
 * @retval true If all the validation and user confirmation was positive
 * @retval false If any of the validation or user confirmation was negative
 */
static bool handle_initiate_query(const starknet_query_t *query);

/**
 * @brief Receives unsigned txn from the host. If reception is successful, it
 * also parses the txn to ensure it's validity.
 * @note In case of any failure, a corresponding message is conveyed to the host
 *
 * @param query Reference to buffer of type starknet_query_t
 * @return true If the txn is received in the internal buffers and is valid
 * @return false If the txn could not be received or it's validation failed
 */
static bool fetch_valid_input(starknet_query_t *query);

/**
 * @brief This function executes user verification flow of the unsigned txn
 * received from the host.
 * @details The user verification flow is different for different type of action
 * types identified from the unsigned txn
 * @note This function expected that the unsigned txn is parsed using the helper
 * function as only few action types are supported currently.
 *
 * @return true If the user accepted the transaction display
 * @return false If any user rejection occured or P0 event occured
 */
static bool get_user_verification(void);

/**
 * @brief Calculates ED25519 curve based signature over the digest of the user
 * verified unsigned txn.
 * @details Seed reconstruction takes place within this function
 *
 * @param signature_buffer Reference to buffer where the signature will be
 * populated
 * @return true If the signature was computed successfully
 * @return false If signature could not be computed - maybe due to some error
 * during seed reconstruction phase
 */
static bool sign_txn(uint8_t *signature_buffer);

/**
 * @brief Sends signature of the STARKNET unsigned txn to the host
 * @details The function waits for the host to send a request of type
 * STARKNET_SIGN_TXN_REQUEST_SIGNATURE_TAG and sends the response
 *
 * @param query Reference to buffer of type starknet_query_t
 * @param signature Reference to signature to be sent to the host
 * @return true If the signature was sent successfully
 * @return false If the signature could not be sent - maybe due to and P0 event
 * or invalid request received from the host
 */
static bool send_signature(starknet_query_t *query, const uint8_t *signature);

/**
 * @brief Represents starknet u256 amount in string upto 6 decimal places
 *
 * @param byte_array Input byte array
 * @param size Size of byte array
 * @param amount_str String representation of amount
 * @param amount_size Size of amount_str
 */

static void stark_amount_get_decimal_str(const uint8_t *byte_array,
                                         const uint8_t size,
                                         char *amount_str,
                                         uint8_t amount_size);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/
static starknet_txn_context_t *starknet_txn_context = NULL;

static bool use_signature_verification = false;

// See example in:
// https://github.com/amanusk/starknet-selector-decoder/blob/main/README.md
static const uint8_t STARKNET_TRANSFER_SELECTOR[STARKNET_BIGNUM_SIZE] = {
    0x00, 0x83, 0xaf, 0xd3, 0xf4, 0xca, 0xed, 0xc6, 0xee, 0xbf, 0x44,
    0x24, 0x6f, 0xe5, 0x4e, 0x38, 0xc9, 0x5e, 0x31, 0x79, 0xa5, 0xec,
    0x9e, 0xa8, 0x17, 0x40, 0xec, 0xa5, 0xb4, 0x82, 0xd1, 0x2e};

// See:
// https://github.com/Cypherock/cypherock-cysync/blob/develop/packages/coin-support-starknet/src/constants.ts;
static const uint8_t STARKNET_STRK_TOKEN_CONTRACT[STARKNET_BIGNUM_SIZE] = {
    0x04, 0x71, 0x8f, 0x5a, 0x0f, 0xc3, 0x4c, 0xc1, 0xaf, 0x16, 0xa1,
    0xcd, 0xee, 0x98, 0xff, 0xb2, 0x0c, 0x31, 0xf5, 0xcd, 0x61, 0xd6,
    0xab, 0x07, 0x20, 0x18, 0x58, 0xf4, 0x28, 0x7c, 0x93, 0x8d};

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/
static bool check_which_request(const starknet_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->sign_txn.which_request) {
    starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                        ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static void send_response(const pb_size_t which_response) {
  starknet_result_t result = init_starknet_result(STARKNET_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = which_response;
  starknet_send_result(&result);
}

static bool validate_request_data(const starknet_sign_txn_request_t *request) {
  bool status = true;

  if (!starknet_derivation_path_guard(
          request->initiate.derivation_path,
          request->initiate.derivation_path_count)) {
    starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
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

static bool handle_initiate_query(const starknet_query_t *query) {
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";

  if (!check_which_request(query, STARKNET_SIGN_TXN_REQUEST_INITIATE_TAG) ||
      !validate_request_data(&query->sign_txn) ||
      !get_wallet_name_by_id(query->sign_txn.initiate.wallet_id,
                             (uint8_t *)wallet_name,
                             starknet_send_error)) {
    return false;
  }

  snprintf(msg,
           sizeof(msg),
           UI_TEXT_SIGN_TXN_PROMPT,
           starknet_app.name,
           wallet_name);
  // Take user consent to sign transaction for the wallet
  if (!core_confirmation(msg, starknet_send_error)) {
    return false;
  }

  set_app_flow_status(STARKNET_SIGN_TXN_STATUS_CONFIRM);
  memcpy(&starknet_txn_context->init_info,
         &query->sign_txn.initiate,
         sizeof(starknet_sign_txn_initiate_request_t));

  send_response(STARKNET_SIGN_TXN_RESPONSE_CONFIRMATION_TAG);
  // show processing screen for a minimum duration (additional time will add due
  // to actual processing)
  delay_scr_init(ui_text_processing, DELAY_SHORT);
  return true;
}

static bool fits_in_bytes(const uint8_t *bytes,
                          pb_size_t size,
                          pb_size_t max_bytes) {
  // ignore leading zero bytes
  for (pb_size_t i = 0; i + max_bytes < size; i++) {
    if (0 != bytes[i]) {
      return false;
    }
  }
  return true;
}

static bool is_gas_amount_valid(const starknet_gas_amount_t *gas) {
  // max_amount is a u64 and max_price_per_unit a u128 when packed for hashing
  return fits_in_bytes(gas->max_amount.bytes, gas->max_amount.size, 8) &&
         fits_in_bytes(
             gas->max_price_per_unit.bytes, gas->max_price_per_unit.size, 16);
}

static bool is_resource_bounds_valid(const starknet_resource_bounds_t *bounds) {
  return is_gas_amount_valid(&bounds->level_1) &&
         is_gas_amount_valid(&bounds->level_2);
}

static bool is_felt_in_field(const uint8_t *bytes, pb_size_t size) {
  // p = 2^251 + 17 * 2^192 + 1, big-endian
  static const uint8_t field_prime[STARKNET_BIGNUM_SIZE] = {
      0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};
  if (STARKNET_BIGNUM_SIZE < size) {
    return false;
  }
  uint8_t padded[STARKNET_BIGNUM_SIZE] = {0};
  memcpy(padded + (STARKNET_BIGNUM_SIZE - size), bytes, size);
  return 0 > memcmp(padded, field_prime, STARKNET_BIGNUM_SIZE);
}

static bool is_call_data_in_field(const starknet_compiled_call_data_t *data) {
  for (pb_size_t i = 0; i < data->value_count; i++) {
    if (!is_felt_in_field(data->value[i].bytes, data->value[i].size)) {
      return false;
    }
  }
  return true;
}

/**
 * The hash reduces every felt modulo p, so a value >= p signs the same hash as
 * value - p: the device would show one value while the signature also
 * authorises another. Starknet felts are always below p, so such values are
 * rejected.
 */
static bool is_invoke_txn_in_field(const starknet_sign_txn_invoke_txn_t *txn) {
  return is_felt_in_field(txn->sender_address, STARKNET_BIGNUM_SIZE) &&
         is_call_data_in_field(&txn->calldata);
}

static bool is_deploy_txn_in_field(
    const starknet_sign_txn_deploy_account_txn_t *txn) {
  return is_felt_in_field(txn->contract_address, STARKNET_BIGNUM_SIZE) &&
         is_felt_in_field(txn->class_hash, STARKNET_BIGNUM_SIZE) &&
         is_felt_in_field(txn->salt, STARKNET_BIGNUM_SIZE) &&
         is_call_data_in_field(&txn->constructor_call_data);
}

static bool fetch_valid_input(starknet_query_t *query) {
  // both the query and the request inside it must be the expected ones
  if (!starknet_get_query(query, STARKNET_QUERY_SIGN_TXN_TAG) ||
      !check_which_request(query, STARKNET_SIGN_TXN_REQUEST_TXN_TAG)) {
    return false;
  }

  // Get txn type
  starknet_txn_context->which_type = query->sign_txn.txn.which_type;
  switch (starknet_txn_context->which_type) {
    case STARKNET_SIGN_TXN_UNSIGNED_TXN_INVOKE_TXN_TAG: {
      starknet_txn_context->invoke_txn = &query->sign_txn.txn.invoke_txn;
      if (!is_resource_bounds_valid(
              &starknet_txn_context->invoke_txn->resource_bound) ||
          !is_invoke_txn_in_field(starknet_txn_context->invoke_txn)) {
        starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
    } break;

    case STARKNET_SIGN_TXN_UNSIGNED_TXN_DEPLOY_TXN_TAG: {
      starknet_txn_context->deploy_txn = &query->sign_txn.txn.deploy_txn;
      if (!is_resource_bounds_valid(
              &starknet_txn_context->deploy_txn->resource_bounds) ||
          !is_deploy_txn_in_field(starknet_txn_context->deploy_txn)) {
        starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
    } break;

    default: {
      // should not reach here;
      starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);

      return false;
    }
  }

  send_response(STARKNET_SIGN_TXN_RESPONSE_UNSIGNED_TXN_ACCEPTED_TAG);
  return true;
}

static void stark_amount_get_decimal_str(const uint8_t *byte_array,
                                         const uint8_t size,
                                         char *amount_str,
                                         uint8_t amount_size) {
  mpz_t num;
  mpz_init(num);
  byte_array_to_mpz(num, byte_array, size);

  char str[100] = "";
  mpz_get_str(str, 10, num);
  uint8_t len = strlen(str);

  if (len < 18) {
    // prepend 0 and decimal point
    snprintf(amount_str, amount_size, "0.");

    // prepend 0s after decimal if required
    uint8_t i = 2;
    for (; i < (18 - len + 2); i++) {
      snprintf(amount_str + i, amount_size - i, "0");
      // stop if more than 6 zeros (value too low)
      if (i == (2 + 6)) {
        break;
      }
    }
    uint8_t offset = 0;
    for (; i < 6 + 2; i++) {    ///< append till reach 6th char
      snprintf(amount_str + i, amount_size - i, "%c", str[offset++]);
    }
    return;
  } else {
    uint8_t i = 0;
    for (; i < (len - 18); i++) {
      snprintf(amount_str + i, amount_size - i, "%c", str[i]);
    }
    // prepend 0 before decimal if required
    uint8_t k = 0;
    if (i == 0) {
      snprintf(amount_str, amount_size, "0");
      i++;
      // set k to 1 incase prepending required
      k = 1;
    }
    snprintf(amount_str + i, amount_size - i, ".");
    i++;
    // add upto 6 decimal characters
    for (uint8_t j = 0; j < 6; j++) {
      snprintf((amount_str + i) + j,
               (amount_size - i) + j,
               "%c",
               str[(i - k - 1) + j]);
    }
  }
}

static void starknet_get_max_fee(const uint8_t *max_amount_bytes,
                                 const uint8_t max_amount_size,
                                 const uint8_t *unit_price_bytes,
                                 const uint8_t unit_price_size,
                                 uint8_t max_fee[STARKNET_BIGNUM_SIZE]) {
  // get max fee = max_amount * unit_price
  mpz_t max_amount, unit_price;
  mpz_init(max_amount);
  mpz_init(unit_price);

  byte_array_to_mpz(max_amount, max_amount_bytes, max_amount_size);
  byte_array_to_mpz(unit_price, unit_price_bytes, unit_price_size);
  mpz_mul(max_amount, max_amount, unit_price);

  mpz_to_byte_array(max_amount, max_fee, STARKNET_BIGNUM_SIZE);
  mpz_clear(max_amount);
  mpz_clear(unit_price);
}

/// Checks that a big-endian felt equals a small value
static bool is_felt_value(const uint8_t *bytes, uint32_t size, uint8_t value) {
  if (0 == size || size > STARKNET_BIGNUM_SIZE) {
    return false;
  }
  for (uint32_t i = 0; i + 1 < size; i++) {
    if (0 != bytes[i]) {
      return false;
    }
  }
  return value == bytes[size - 1];
}

static bool is_supported_invoke_calldata(void) {
  // exactly one call with 3 calldata items:
  // [call count = 1, to, selector, calldata length = 3, recipient, low, high]
  // so no other call can be appended that is signed but not shown
  const starknet_compiled_call_data_t *calldata =
      &starknet_txn_context->invoke_txn->calldata;
  if (7 != calldata->value_count ||
      !is_felt_value(calldata->value[0].bytes, calldata->value[0].size, 1) ||
      !is_felt_value(calldata->value[3].bytes, calldata->value[3].size, 3)) {
    return false;
  }
  {
    const uint32_t tgt_size =
        starknet_txn_context->invoke_txn->calldata.value[1].size;
    if (tgt_size != STARKNET_BIGNUM_SIZE) {
      return false;
    }
    uint8_t tgt_padded[STARKNET_BIGNUM_SIZE] = {0};
    memcpy(tgt_padded,
           starknet_txn_context->invoke_txn->calldata.value[1].bytes,
           tgt_size);
    if (memcmp(tgt_padded,
               STARKNET_STRK_TOKEN_CONTRACT,
               STARKNET_BIGNUM_SIZE) != 0) {
      return false;
    }
  }
  // enforce the invoked selector == transfer().
  {
    const uint32_t sel_size =
        starknet_txn_context->invoke_txn->calldata.value[2].size;
    if (sel_size > STARKNET_BIGNUM_SIZE) {
      return false;
    }
    uint8_t sel_padded[STARKNET_BIGNUM_SIZE] = {0};
    memcpy(sel_padded + (STARKNET_BIGNUM_SIZE - sel_size),
           starknet_txn_context->invoke_txn->calldata.value[2].bytes,
           sel_size);
    if (memcmp(sel_padded, STARKNET_TRANSFER_SELECTOR, STARKNET_BIGNUM_SIZE) !=
        0) {
      return false;
    }
  }
  // high word must be 0, else actual amount >> shown amount.
  for (uint32_t k = 0;
       k < starknet_txn_context->invoke_txn->calldata.value[6].size;
       k++) {
    if (starknet_txn_context->invoke_txn->calldata.value[6].bytes[k] != 0) {
      return false;
    }
  }
  if (starknet_txn_context->invoke_txn->calldata.value[4].size !=
      STARKNET_BIGNUM_SIZE) {
    return false;
  }
  return true;
}

static bool get_invoke_txn_user_verification() {
  if (!is_supported_invoke_calldata()) {
    starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                        ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // verify address
  char address[100] = "0x";
  byte_array_to_hex_string(
      starknet_txn_context->invoke_txn->calldata.value[4].bytes,
      STARKNET_BIGNUM_SIZE,
      &address[2],
      sizeof(address));

  if (use_signature_verification) {
    if (!exchange_validate_stored_signature(address, sizeof(address))) {
      return false;
    }
  }

  if (!core_scroll_page(ui_text_verify_address, address, starknet_send_error)) {
    return false;
  }

  // Verify Amount
  char amount_str[200] = "";
  stark_amount_get_decimal_str(
      starknet_txn_context->invoke_txn->calldata.value[5]
          .bytes,    ///< index for amount is 5th
      starknet_txn_context->invoke_txn->calldata.value[5].size,
      amount_str,
      sizeof(amount_str));

  char display[200] = {'\0'};
  snprintf(display,
           sizeof(display),
           UI_TEXT_VERIFY_AMOUNT,
           amount_str,
           starknet_app.lunit1_name);

  if (!core_confirmation(display, starknet_send_error)) {
    return false;
  }

  // Verify gas fee
  memzero(amount_str, sizeof(amount_str));

  // calculate l1 max fee
  uint8_t max_fee[STARKNET_BIGNUM_SIZE] = {0};
  starknet_get_max_fee(
      starknet_txn_context->invoke_txn->resource_bound.level_1.max_amount.bytes,
      starknet_txn_context->invoke_txn->resource_bound.level_1.max_amount.size,
      starknet_txn_context->invoke_txn->resource_bound.level_1
          .max_price_per_unit.bytes,
      starknet_txn_context->invoke_txn->resource_bound.level_1
          .max_price_per_unit.size,
      max_fee);
  stark_amount_get_decimal_str(
      max_fee, STARKNET_BIGNUM_SIZE, amount_str, sizeof(amount_str));

  memzero(display, sizeof(display));
  snprintf(display,
           sizeof(display),
           "Verify L1 Max Fee\n%s\n%s",
           amount_str,
           starknet_app.lunit1_name);

  if (!core_confirmation(display, starknet_send_error)) {
    return false;
  }

  memzero(amount_str, sizeof(amount_str));
  uint8_t l2_max_fee[STARKNET_BIGNUM_SIZE] = {0};
  starknet_get_max_fee(
      starknet_txn_context->invoke_txn->resource_bound.level_2.max_amount.bytes,
      starknet_txn_context->invoke_txn->resource_bound.level_2.max_amount.size,
      starknet_txn_context->invoke_txn->resource_bound.level_2
          .max_price_per_unit.bytes,
      starknet_txn_context->invoke_txn->resource_bound.level_2
          .max_price_per_unit.size,
      l2_max_fee);
  stark_amount_get_decimal_str(
      l2_max_fee, STARKNET_BIGNUM_SIZE, amount_str, sizeof(amount_str));

  memzero(display, sizeof(display));
  snprintf(display,
           sizeof(display),
           "Verify L2 Max Fee\n%s\n%s",
           amount_str,
           starknet_app.lunit1_name);

  if (!core_confirmation(display, starknet_send_error)) {
    return false;
  }

  return true;
}

static bool get_deploy_txn_user_verification() {
  // verify address
  char address[100] = "0x";

  byte_array_to_hex_string(starknet_txn_context->deploy_txn->contract_address,
                           STARKNET_BIGNUM_SIZE,
                           &address[2],
                           sizeof(address));

  if (!core_scroll_page(ui_text_verify_address, address, starknet_send_error)) {
    return false;
  }

  // Verify gas fee
  char amount_str[100] = "";

  // calculate l1 max fee
  uint8_t max_fee[STARKNET_BIGNUM_SIZE] = {0};
  starknet_get_max_fee(
      starknet_txn_context->deploy_txn->resource_bounds.level_1.max_amount
          .bytes,
      starknet_txn_context->deploy_txn->resource_bounds.level_1.max_amount.size,
      starknet_txn_context->deploy_txn->resource_bounds.level_1
          .max_price_per_unit.bytes,
      starknet_txn_context->deploy_txn->resource_bounds.level_1
          .max_price_per_unit.size,
      max_fee);
  stark_amount_get_decimal_str(
      max_fee, STARKNET_BIGNUM_SIZE, amount_str, sizeof(amount_str));

  char display[200] = {'\0'};
  snprintf(display,
           sizeof(display),
           "Verify L1 Max Fee\n%s\n%s",
           amount_str,
           starknet_app.lunit1_name);

  if (!core_confirmation(display, starknet_send_error)) {
    return false;
  }

  // L2 bounds are signed as well, so their max fee is shown too
  memzero(amount_str, sizeof(amount_str));
  uint8_t l2_max_fee[STARKNET_BIGNUM_SIZE] = {0};
  starknet_get_max_fee(
      starknet_txn_context->deploy_txn->resource_bounds.level_2.max_amount
          .bytes,
      starknet_txn_context->deploy_txn->resource_bounds.level_2.max_amount.size,
      starknet_txn_context->deploy_txn->resource_bounds.level_2
          .max_price_per_unit.bytes,
      starknet_txn_context->deploy_txn->resource_bounds.level_2
          .max_price_per_unit.size,
      l2_max_fee);
  stark_amount_get_decimal_str(
      l2_max_fee, STARKNET_BIGNUM_SIZE, amount_str, sizeof(amount_str));

  memzero(display, sizeof(display));
  snprintf(display,
           sizeof(display),
           "Verify L2 Max Fee\n%s\n%s",
           amount_str,
           starknet_app.lunit1_name);

  if (!core_confirmation(display, starknet_send_error)) {
    return false;
  }

  return true;
}

static bool get_user_verification(void) {
  bool user_verified = false;

  switch (starknet_txn_context->which_type) {
    case STARKNET_SIGN_TXN_UNSIGNED_TXN_INVOKE_TXN_TAG: {
      user_verified = get_invoke_txn_user_verification();

    } break;

    case STARKNET_SIGN_TXN_UNSIGNED_TXN_DEPLOY_TXN_TAG: {
      // a deploy has no recipient to check against the swap signature
      if (use_signature_verification) {
        starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
        break;
      }
      user_verified = get_deploy_txn_user_verification();

    } break;
  }

  if (user_verified) {
    set_app_flow_status(STARKNET_SIGN_TXN_STATUS_VERIFY);
  }

  return user_verified;
}

static bool sign_txn(uint8_t *signature_buffer) {
  uint8_t seed[64] = {0};
  if (!reconstruct_seed(starknet_txn_context->init_info.wallet_id,
                        seed,
                        starknet_send_error)) {
    memzero(seed, sizeof(seed));
    return false;
  }

  set_app_flow_status(STARKNET_SIGN_TXN_STATUS_SEED_GENERATED);

  uint8_t stark_key[STARKNET_BIGNUM_SIZE] = {0};
  uint8_t stark_pub_key[STARKNET_PUB_KEY_SIZE] = {0};
  bool key_derived = starknet_derive_key_from_seed(
      seed,
      starknet_txn_context->init_info.derivation_path,
      starknet_txn_context->init_info.derivation_path_count,
      stark_key,
      stark_pub_key);
  memzero(seed, sizeof(seed));
  if (!key_derived) {
    // the error was already sent by the derivation; do not sign with an
    // all-zero key
    memzero(stark_key, sizeof(stark_key));
    return false;
  }

  // an invoke must be sent from, and a deployment must be of, the user's own
  // account: the one the receive flow shows for this key. The sender is signed
  // but not shown.
  const uint8_t *account =
      STARKNET_SIGN_TXN_UNSIGNED_TXN_DEPLOY_TXN_TAG ==
              starknet_txn_context->which_type
          ? starknet_txn_context->deploy_txn->contract_address
          : starknet_txn_context->invoke_txn->sender_address;
  if (!starknet_is_own_argent_address(stark_pub_key, account)) {
    memzero(stark_key, sizeof(stark_key));
    starknet_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                        ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // calculate txn hash
  felt_t hash_felt = {0};
  switch (starknet_txn_context->which_type) {
    case STARKNET_SIGN_TXN_UNSIGNED_TXN_INVOKE_TXN_TAG: {
      calculate_txn_hash((void *)starknet_txn_context->invoke_txn,
                         STARKNET_SIGN_TXN_UNSIGNED_TXN_INVOKE_TXN_TAG,
                         hash_felt);
    } break;

    case STARKNET_SIGN_TXN_UNSIGNED_TXN_DEPLOY_TXN_TAG: {
      calculate_txn_hash((void *)starknet_txn_context->deploy_txn,
                         STARKNET_SIGN_TXN_UNSIGNED_TXN_DEPLOY_TXN_TAG,
                         hash_felt);

    } break;
  }
  uint8_t hash[STARKNET_BIGNUM_SIZE] = {0};
  felt_t_to_hex(hash_felt, hash);

  // generate signature
  int sign_status =
      starknet_sign_digest(stark_curve, stark_key, hash, signature_buffer);
  memzero(stark_key, sizeof(stark_key));
  if (0 != sign_status) {
    memzero(signature_buffer, 64);
    starknet_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return false;
  }

  return true;
}

static bool send_signature(starknet_query_t *query, const uint8_t *signature) {
  starknet_result_t result = init_starknet_result(STARKNET_RESULT_SIGN_TXN_TAG);
  result.sign_txn.which_response = STARKNET_SIGN_TXN_RESPONSE_SIGNATURE_TAG;

  if (!starknet_get_query(query, STARKNET_QUERY_SIGN_TXN_TAG) ||
      !check_which_request(query, STARKNET_SIGN_TXN_REQUEST_SIGNATURE_TAG)) {
    return false;
  }

  memcpy(&result.sign_txn.signature.signature[0],
         signature,
         sizeof(result.sign_txn.signature.signature));
  starknet_send_result(&result);
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void starknet_sign_transaction(starknet_query_t *query) {
  starknet_init();
  starknet_txn_context =
      (starknet_txn_context_t *)malloc(sizeof(starknet_txn_context_t));
  if (NULL == starknet_txn_context) {
    stark_clear();
    starknet_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return;
  }
  memzero(starknet_txn_context, sizeof(starknet_txn_context_t));

  uint8_t signature[64] = {0};
  memzero(signature, sizeof(signature));

  if (handle_initiate_query(query) && fetch_valid_input(query) &&
      get_user_verification() && sign_txn(signature) &&
      send_signature(query, (const uint8_t *)signature)) {
    exchange_app_complete_caq();
    delay_scr_init(ui_text_check_cysync, DELAY_TIME);
  }

  memzero(signature, sizeof(signature));
  stark_clear();

  if (starknet_txn_context) {
    free(starknet_txn_context);
    starknet_txn_context = NULL;
  }

  return;
}
