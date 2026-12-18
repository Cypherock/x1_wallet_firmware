/**
 * @file    evm_user_verification.c
 * @author  Cypherock X1 Team
 * @brief   Apis for user verification of all different transaction type info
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

#include "evm_user_verification.h"

#include <stdlib.h>

#include "address.h"
#include "constant_texts.h"
#include "evm_api.h"
#include "evm_priv.h"
#include "exchange_main.h"
#include "flash_api.h"
#include "ui_core_confirm.h"
#include "ui_screens.h"
#include "utils.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/
/// Decimal amount: a 256-bit value has up to 78 digits, plus the point and the
/// terminator (the 34 bytes used before cut large token amounts short)
#define EVM_AMOUNT_STR_SIZE 80
/// Amount screen: the prompt, the amount and the unit (40 bytes dropped the
/// unit and digits)
#define EVM_DISPLAY_STR_SIZE 160

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool evm_verify_transfer(const evm_txn_context_t *txn_context) {
  bool status = false;
  char address[43] = "0x";
  const uint8_t *to_address = NULL;
  const char *unit = evm_get_asset_symbol(txn_context);
  char value[EVM_AMOUNT_STR_SIZE] = {'\0'};
  char hex_str[ETH_VALUE_HEX_STR_SIZE] = {'\0'};
  char display[EVM_DISPLAY_STR_SIZE] = "";

  // TODO: verify transaction nonce; this is pending on settings option
#if 0
  // TODO: convert byte to value
  if (!core_scroll_page("Verify nonce", address, evm_send_error)) {
    return status;
  }
#endif

  // verify recipient address; TODO: handle harmony address encoding
  eth_get_to_address(txn_context, &to_address);
  ethereum_address_checksum(
      to_address, &address[2], false, g_evm_app->chain_id);
  snprintf(
      display, sizeof(display), UI_TEXT_SEND_PROMPT, unit, g_evm_app->name);

  if (txn_context->use_signature_verification) {
    if (!exchange_validate_stored_signature(address, sizeof(address))) {
      return status;
    }
  }

  if (!core_scroll_page(NULL, display, evm_send_error) ||
      !core_scroll_page(ui_text_verify_address, address, evm_send_error)) {
    return status;
  }

  // verify recipient amount
  uint8_t len = eth_get_value(txn_context, hex_str);
  if (!convert_byte_array_to_decimal_string(
          len, evm_get_decimal(txn_context), hex_str, value, sizeof(value))) {
    evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return status;
  }

  snprintf(display, sizeof(display), UI_TEXT_VERIFY_AMOUNT, value, unit);
  if (!core_confirmation(display, evm_send_error)) {
    return status;
  }

  // verify transaction fee
  unit = g_evm_app->lunit_name;
  if (!eth_get_fee_string(
          &txn_context->transaction_info, value, sizeof(value), ETH_DECIMAL)) {
    evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return status;
  }
  snprintf(display, sizeof(display), UI_TEXT_SEND_TXN_FEE, value, unit);
  if (!core_scroll_page(UI_TEXT_TXN_FEE, display, evm_send_error)) {
    return status;
  }

  return true;
}

bool evm_verify_swap_token_recipient(const evm_txn_context_t *txn_context) {
  const evm_unsigned_txn *utxn = &txn_context->transaction_info;
  // transfer(address,uint256): selector, then the recipient and amount words;
  // the recipient word holds a 20-byte address after 12 zero bytes
  const uint8_t *recipient_word = utxn->data + EVM_FUNC_SIGNATURE_LENGTH;
  if (EVM_TXN_KNOWN_FUNC_SIG != txn_context->txn_type ||
      (EVM_FUNC_SIGNATURE_LENGTH + 2 * EVM_FUNC_PARAM_BLOCK_LENGTH) !=
          utxn->data_size ||
      EVM_transfer_TAG != U32_READ_BE_ARRAY(utxn->data) ||
      !is_zero(utxn->value, utxn->value_size[0]) ||
      !is_zero(recipient_word, EVM_FUNC_PARAM_BLOCK_LENGTH - 20)) {
    evm_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                   ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  char address[43] = "0x";
  ethereum_address_checksum(recipient_word + EVM_FUNC_PARAM_BLOCK_LENGTH - 20,
                            &address[2],
                            false,
                            g_evm_app->chain_id);
  return exchange_validate_stored_signature(address, sizeof(address));
}

bool evm_verify_clear_signing(const evm_txn_context_t *txn_context) {
  char address[43] = "0x";
  const uint8_t *to_address = NULL;
  const char *unit = g_evm_app->lunit_name;
  char hex_str[ETH_VALUE_HEX_STR_SIZE] = {'\0'};
  char value[EVM_AMOUNT_STR_SIZE] = {'\0'};
  char fee[EVM_AMOUNT_STR_SIZE] = "";
  char display[EVM_DISPLAY_STR_SIZE] = "";

  // show warning for not-whitelisted contracts; take user consent
  to_address = txn_context->transaction_info.to_address;
  ethereum_address_checksum(
      to_address, &address[2], false, g_evm_app->chain_id);
  delay_scr_init(ui_text_unverified_contract, DELAY_TIME);

  if (!core_scroll_page(ui_text_verify_contract, address, evm_send_error)) {
    return false;
  }

  // verify recipient amount
  uint8_t zeros[32] = {0};
  if (memcmp(txn_context->transaction_info.value,
             zeros,
             txn_context->transaction_info.value_size[0]) != 0) {
    uint8_t len = eth_get_value(txn_context, hex_str);
    if (!convert_byte_array_to_decimal_string(
            len, evm_get_decimal(txn_context), hex_str, value, sizeof(value))) {
      evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
      return false;
    }

    snprintf(display, sizeof(display), UI_TEXT_VERIFY_AMOUNT, value, unit);
    if (!core_confirmation(display, evm_send_error)) {
      return false;
    }
  }

  // verify transaction fee
  if (!eth_get_fee_string(
          &txn_context->transaction_info, fee, sizeof(fee), ETH_DECIMAL)) {
    evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return false;
  }
  snprintf(display, sizeof(display), UI_TEXT_SEND_TXN_FEE, fee, unit);
  if (!core_scroll_page(UI_TEXT_TXN_FEE, display, evm_send_error)) {
    return false;
  }

  ui_display_node *ui_node = txn_context->display_node;
  while (NULL != ui_node) {
    if (!core_scroll_page(ui_node->title, ui_node->value, evm_send_error)) {
      return false;
    }
    ui_node = ui_node->next;
  }
  /**
   * The function ETH_ExtractArguments prepares the list of display nodes
   * containing presentable strings. The function reserves heap memory for the
   * list elements. This is the earliest safe point to free the memory.
   */
  cy_free();
  return true;
}

bool evm_verify_blind_signing(const evm_txn_context_t *txn_context) {
  bool status = false;
  const uint8_t *to_address = NULL;
  char address[43] = "0x";
  char fee[EVM_AMOUNT_STR_SIZE] = "";
  char display[EVM_DISPLAY_STR_SIZE] = "";
  char amount_display[EVM_DISPLAY_STR_SIZE] = "";
  uint8_t zeros[32] = {0};
  bool verify_amount = false;
  const char *unit = g_evm_app->lunit_name;

  // TODO: decide on handling blind signing via wallet setting
  to_address = txn_context->transaction_info.to_address;
  ethereum_address_checksum(
      to_address, &address[2], false, g_evm_app->chain_id);

  if (!eth_get_fee_string(
          &txn_context->transaction_info, fee, sizeof(fee), ETH_DECIMAL)) {
    evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return false;
  }
  snprintf(display, sizeof(display), UI_TEXT_SEND_TXN_FEE, fee, unit);

  // verify recipient amount
  if (memcmp(txn_context->transaction_info.value,
             zeros,
             txn_context->transaction_info.value_size[0]) != 0) {
    verify_amount = true;
    char hex_str[ETH_VALUE_HEX_STR_SIZE] = {'\0'};
    char value[EVM_AMOUNT_STR_SIZE] = {'\0'};
    uint8_t len = eth_get_value(txn_context, hex_str);
    if (!convert_byte_array_to_decimal_string(
            len, evm_get_decimal(txn_context), hex_str, value, sizeof(value))) {
      evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
      return false;
    }

    snprintf(amount_display,
             sizeof(amount_display),
             UI_TEXT_VERIFY_AMOUNT,
             value,
             unit);
  }

  if (is_raw_calldata_enabled()) {
    uint64_t data_size = txn_context->transaction_info.data_size;
    // data_size is bounded only by EVM_TRANSACTION_SIZE_CAP
    // a stack VLA of (2*data_size+3) would exhaust the stack
    size_t data_str_len = 2 + (size_t)data_size * 2 + 1;
    char *data_str = (char *)malloc(data_str_len);
    if (NULL == data_str) {
      evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
      return status;
    }
    snprintf(data_str, data_str_len, "0x");
    byte_array_to_hex_string(txn_context->transaction_info.data,
                             data_size,
                             data_str + 2,
                             data_str_len - 2);
    if (!core_scroll_page(ui_text_verify_contract, address, evm_send_error) ||
        (verify_amount && !core_confirmation(amount_display, evm_send_error)) ||
        !core_scroll_page(UI_TEXT_TXN_FEE, display, evm_send_error) ||
        !core_scroll_page(UI_TEXT_CALLDATA, data_str, evm_send_error)) {
      free(data_str);
      return status;
    }
    free(data_str);
  } else {
    char path_str[64] = "";
    const uint32_t *hd_path = txn_context->init_info.derivation_path;
    size_t depth = txn_context->init_info.derivation_path_count;
    hd_path_array_to_string(hd_path, depth, false, path_str, sizeof(path_str));

    // show warning for unknown EVM function; take user consent
    if (!core_confirmation(UI_TEXT_BLIND_SIGNING_WARNING, evm_send_error) ||
        !core_scroll_page(UI_TEXT_VERIFY_HD_PATH, path_str, evm_send_error) ||
        !core_scroll_page(ui_text_verify_contract, address, evm_send_error) ||
        (verify_amount && !core_confirmation(amount_display, evm_send_error)) ||
        !core_scroll_page(UI_TEXT_TXN_FEE, display, evm_send_error)) {
      return status;
    }
  }

  return true;
}

bool evm_verify_staking(const evm_txn_context_t *txn_context) {
  char address[43] = "0x";
  char hex_str[ETH_VALUE_HEX_STR_SIZE] = {'\0'};
  char value[EVM_AMOUNT_STR_SIZE] = {'\0'};
  char fee[EVM_AMOUNT_STR_SIZE] = {'\0'};
  char display[EVM_DISPLAY_STR_SIZE] = "";
  const char *unit = g_evm_app->lunit_name;
  const char *amount_unit = evm_get_asset_symbol(txn_context);
  const evm_unsigned_txn *utxn = &txn_context->transaction_info;
  const char *prompt = NULL;
  // 32-byte amount word in the calldata; NULL if the amount is the txn value
  const uint8_t *calldata_amount = NULL;
  bool has_amount = true;
  bool is_infinite = false;
  uint8_t len = 0;

  switch (txn_context->txn_type) {
    case EVM_TXN_STAKE:
      prompt = ui_text_stake_eth_everstake;
      len = eth_get_value(txn_context, hex_str);
      break;
    case EVM_TXN_UNSTAKE:
      prompt = ui_text_unstake_eth_everstake;
      calldata_amount = utxn->data + EVM_FUNC_SIGNATURE_LENGTH;
      break;
    case EVM_TXN_CLAIM_UNSTAKED:
      prompt = ui_text_claim_unstaked_eth_everstake;
      has_amount = false;
      break;
    case EVM_TXN_POL_APPROVE:
      prompt = ui_text_approve_pol_staking;
      // amount is the second argument; 2^96 and above is shown as infinite
      calldata_amount =
          utxn->data + EVM_FUNC_SIGNATURE_LENGTH + EVM_FUNC_PARAM_BLOCK_LENGTH;
      is_infinite = !is_zero(calldata_amount, 20);
      break;
    case EVM_TXN_POL_STAKE:
      prompt = ui_text_stake_pol_everstake;
      calldata_amount = utxn->data + EVM_FUNC_SIGNATURE_LENGTH;
      break;
    case EVM_TXN_POL_UNSTAKE:
      prompt = ui_text_unstake_pol_everstake;
      calldata_amount = utxn->data + EVM_FUNC_SIGNATURE_LENGTH;
      break;
    case EVM_TXN_POL_CLAIM_UNSTAKED:
      prompt = ui_text_claim_unstaked_pol_everstake;
      has_amount = false;
      break;
    case EVM_TXN_POL_CLAIM_REWARDS:
      prompt = ui_text_claim_rewards_pol_everstake;
      has_amount = false;
      break;
    case EVM_TXN_POL_RESTAKE:
      prompt = ui_text_restake_pol_everstake;
      has_amount = false;
      break;
    default:
      // cannot reach
      return false;
  }

  if (NULL != calldata_amount) {
    byte_array_to_hex_string(calldata_amount,
                             EVM_FUNC_PARAM_BLOCK_LENGTH,
                             hex_str,
                             ETH_VALUE_HEX_STR_SIZE);
    len = 2 * EVM_FUNC_PARAM_BLOCK_LENGTH;
  }

  ethereum_address_checksum(
      utxn->to_address, &address[2], false, g_evm_app->chain_id);

  if (!core_scroll_page(NULL, prompt, evm_send_error) ||
      !core_scroll_page(ui_text_verify_contract, address, evm_send_error)) {
    return false;
  }

  if (has_amount) {
    if (is_infinite) {
      delay_scr_init(ui_text_unlimited_approval, DELAY_TIME);
      snprintf(display,
               sizeof(display),
               UI_TEXT_VERIFY_AMOUNT,
               ui_text_infinite,
               amount_unit);
    } else {
      if (!convert_byte_array_to_decimal_string(
              len, ETH_DECIMAL, hex_str, value, sizeof(value))) {
        evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
        return false;
      }
      snprintf(
          display, sizeof(display), UI_TEXT_VERIFY_AMOUNT, value, amount_unit);
    }
    if (!core_confirmation(display, evm_send_error)) {
      return false;
    }
  }

  if (!eth_get_fee_string(utxn, fee, sizeof(fee), ETH_DECIMAL)) {
    evm_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return false;
  }
  snprintf(display, sizeof(display), UI_TEXT_SEND_TXN_FEE, fee, unit);
  if (!core_scroll_page(UI_TEXT_TXN_FEE, display, evm_send_error)) {
    return false;
  }

  return true;
}
