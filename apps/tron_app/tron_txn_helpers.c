/**
 * @file    tron_txn_helpers.c
 * @author  Cypherock X1 Team
 * @brief   Helper implementation for interpreting and signing tron
 *          transactions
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
#include "tron_txn_helpers.h"

#include <pb_decode.h>
#include <string.h>
#include <tron/tron.pb.h>

#include "tron_priv.h"
/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

// Transaction.raw field numbers (tron.proto); the fields ignored by the
// decoder have no generated tag
#define RAW_REF_BLOCK_BYTES_TAG 1
#define RAW_REF_BLOCK_NUM_TAG 3
#define RAW_REF_BLOCK_HASH_TAG 4
#define RAW_EXPIRATION_TAG 8
#define RAW_TIMESTAMP_TAG 14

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

/**
 * @brief Checks that the raw transaction holds only the fields a transfer
 * needs, each at most once.
 * @details The whole raw transaction is signed, but only the contract and
 * fee_limit are shown. The network charges bandwidth for every byte and a fee
 * for a memo (custom_data), so a field the device skips could hide a cost.
 * auths, custom_data, scripts and unknown fields are rejected.
 */
static bool has_only_transfer_fields(const uint8_t *buf, size_t size) {
  pb_istream_t stream = pb_istream_from_buffer(buf, size);
  uint32_t seen = 0;

  while (0 < stream.bytes_left) {
    pb_wire_type_t wire_type = PB_WT_VARINT;
    uint32_t tag = 0;
    bool eof = false;
    if (!pb_decode_tag(&stream, &wire_type, &tag, &eof) || eof) {
      return false;
    }

    switch (tag) {
      case RAW_REF_BLOCK_BYTES_TAG:
      case RAW_REF_BLOCK_NUM_TAG:
      case RAW_REF_BLOCK_HASH_TAG:
      case RAW_EXPIRATION_TAG:
      case TRON_TRANSACTION_RAW_CONTRACT_TAG:
      case RAW_TIMESTAMP_TAG:
      case TRON_TRANSACTION_RAW_FEE_LIMIT_TAG:
        break;
      default:
        return false;
    }
    if (0 != (seen & (1UL << tag))) {
      return false;
    }
    seen |= 1UL << tag;

    if (!pb_skip_field(&stream, wire_type)) {
      return false;
    }
  }

  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/
int tron_byte_array_to_raw_txn(uint8_t *byte_array,
                               size_t size,
                               tron_transaction_raw_t *raw_txn) {
  if (byte_array == NULL || raw_txn == NULL)
    return 1;
  memzero(raw_txn, sizeof(tron_transaction_raw_t));

  if (!has_only_transfer_fields(byte_array, size)) {
    return -1;
  }

  pb_istream_t stream = pb_istream_from_buffer(byte_array, size);

  if (!pb_decode(&stream, TRON_TRANSACTION_RAW_FIELDS, raw_txn)) {
    return -1;
  }

  return 0;
}

int tron_validate_unsigned_txn(const tron_transaction_raw_t *raw_txn) {
  if (NULL == raw_txn || NULL == raw_txn->contract) {
    return 1;
  }

  if (raw_txn->contract_count != 1) {
    tron_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                    ERROR_DATA_FLOW_INVALID_DATA);
    return 1;
  }

  return 0;
}
