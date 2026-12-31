/**
 * @file    cardano_txn_parser.c
 * @author  Cypherock X1 Team
 * @brief   Cardano transaction body parser
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include "cardano_txn_parser.h"

#include <string.h>

#include "cardano_helpers.h"
#include "cbor.h"
#include "segwit_addr.h"

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define TXN_BODY_INPUTS 0
#define TXN_BODY_OUTPUTS 1
#define TXN_BODY_FEE 2
#define TXN_BODY_TTL 3

/* inputs are a set (tag 258) since Conway, a plain array before:
 * https://github.com/IntersectMBO/cardano-ledger/blob/9ef91412eec246062fa811513bc7e3f5d472c0fb/eras/conway/impl/cddl/data/conway.cddl#L130
 */
#define CBOR_SET_TAG 258

/* address header: high nibble type, low nibble network, see the header
 * types table of CIP-19: https://cips.cardano.org/cip/CIP-0019 */
#define ADDR_TYPE_BASE_MAX 3
#define ADDR_TYPE_ENTERPRISE_KEY 6
#define ADDR_TYPE_ENTERPRISE_SCRIPT 7

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool is_array_with_items(const cbor_item_t *item) {
  return cbor_isa_array(item) && 0 < cbor_array_size(item);
}

static bool parse_inputs(cbor_item_t *value) {
  if (!cbor_isa_tag(value)) {
    return is_array_with_items(value);
  }

  if (CBOR_SET_TAG != cbor_tag_value(value)) {
    return false;
  }

  cbor_item_t *tagged = cbor_tag_item(value);
  const bool status = is_array_with_items(tagged);
  cbor_decref(&tagged);
  return status;
}

static bool parse_address(const cbor_item_t *item, cardano_output *out) {
  if (!cbor_isa_bytestring(item) || !cbor_bytestring_is_definite(item)) {
    return false;
  }

  const size_t length = cbor_bytestring_length(item);
  const uint8_t *bytes = cbor_bytestring_handle(item);
  if (1 > length || NULL == bytes) {
    return false;
  }

  const uint8_t type = bytes[0] >> 4;
  const uint8_t network = bytes[0] & 0x0f;
  size_t expected_length = 0;
  if (ADDR_TYPE_BASE_MAX >= type) {
    expected_length = CARDANO_BASE_ADDR_SIZE;
  } else if (ADDR_TYPE_ENTERPRISE_KEY == type ||
             ADDR_TYPE_ENTERPRISE_SCRIPT == type) {
    expected_length = CARDANO_ENTERPRISE_ADDR_SIZE;
  }

  if (0 == expected_length || expected_length != length ||
      CARDANO_NETWORK_ID != network) {
    return false;
  }

  memcpy(out->raw_addr, bytes, length);
  out->raw_addr_len = length;

  /* 5 bit symbols: ceil(57 * 8 / 5) = 92 */
  uint8_t addr_5bit[96] = {0};
  size_t addr_5bit_len = 0;
  return convert_bits_bech32(addr_5bit, &addr_5bit_len, bytes, length) &&
         1 == bech32_encode((char *)out->receiver_addr,
                            PAYMENT_BECH32_PREFIX,
                            addr_5bit,
                            addr_5bit_len,
                            BECH32_ENCODING_BECH32);
}

static bool parse_outputs(const cbor_item_t *value, cardano_parsed_info *out) {
  if (!is_array_with_items(value) ||
      CARDANO_MAX_OUTPUTS < cbor_array_size(value)) {
    return false;
  }

  const size_t count = cbor_array_size(value);
  cbor_item_t **outputs = cbor_array_handle(value);

  for (size_t index = 0; index < count; index++) {
    const cbor_item_t *output = outputs[index];
    cardano_output *parsed = &out->outputs[index];

    /* legacy [address, lovelace] form only (alonzo_transaction_output without
     * a datum hash): map form outputs and native tokens ([lovelace, assets] as
     * the value) are not shown by the device.
     * https://github.com/IntersectMBO/cardano-ledger/blob/9ef91412eec246062fa811513bc7e3f5d472c0fb/eras/conway/impl/cddl/data/conway.cddl#L138-L140
     */
    if (!cbor_isa_array(output) || 2 != cbor_array_size(output)) {
      return false;
    }

    cbor_item_t **fields = cbor_array_handle(output);
    if (!parse_address(fields[0], parsed) || !cbor_isa_uint(fields[1])) {
      return false;
    }

    parsed->receive_amount = cbor_get_int(fields[1]);
    parsed->is_change = false;
  }

  out->outputs_count = (uint8_t)count;
  return true;
}

static bool parse_body(const cbor_item_t *body, cardano_parsed_info *out) {
  if (!cbor_isa_map(body)) {
    return false;
  }

  const size_t count = cbor_map_size(body);
  const struct cbor_pair *pairs = cbor_map_handle(body);
  uint8_t seen = 0;

  for (size_t index = 0; index < count; index++) {
    if (!cbor_isa_uint(pairs[index].key)) {
      return false;
    }

    const uint64_t key = cbor_get_int(pairs[index].key);
    /* anything beyond inputs, outputs, fee and ttl can move value or change
     * what is signed without being shown, e.g. certificates (4) or
     * withdrawals (5), so it is not accepted */
    if (TXN_BODY_TTL < key || 0 != (seen & (1 << key))) {
      return false;
    }
    seen |= (uint8_t)(1 << key);

    cbor_item_t *value = pairs[index].value;
    bool status = false;
    switch (key) {
      case TXN_BODY_INPUTS:
        status = parse_inputs(value);
        break;
      case TXN_BODY_OUTPUTS:
        status = parse_outputs(value, out);
        break;
      case TXN_BODY_FEE:
        status = cbor_isa_uint(value);
        if (status) {
          out->fees = cbor_get_int(value);
        }
        break;
      case TXN_BODY_TTL:
        status = cbor_isa_uint(value);
        break;
      default:
        break;
    }

    if (!status) {
      return false;
    }
  }

  const uint8_t required =
      (1 << TXN_BODY_INPUTS) | (1 << TXN_BODY_OUTPUTS) | (1 << TXN_BODY_FEE);
  return required == (seen & required);
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool cardano_parse_txn_body(const uint8_t *txn,
                            size_t txn_size,
                            cardano_parsed_info *out) {
  if (NULL == txn || NULL == out || 0 == txn_size ||
      CARDANO_MAX_TXN_SIZE < txn_size) {
    return false;
  }

  memset(out, 0, sizeof(cardano_parsed_info));

  struct cbor_load_result result = {0};
  cbor_item_t *body = cbor_load(txn, txn_size, &result);
  if (NULL == body) {
    return false;
  }

  /* the whole buffer is signed, so all of it has to be the parsed body */
  bool status = CBOR_ERR_NONE == result.error.code && txn_size == result.read &&
                parse_body(body, out);

  cbor_decref(&body);
  if (!status) {
    memset(out, 0, sizeof(cardano_parsed_info));
  }
  return status;
}
