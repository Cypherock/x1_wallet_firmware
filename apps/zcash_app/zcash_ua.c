/**
 * @file    zcash_ua.c
 * @author  Cypherock X1 Team
 * @brief   Unified address (ZIP 316) decoding for Zcash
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

#include "zcash_ua.h"

#include <string.h>

#include "f4jumble.h"
#include "segwit_addr.h"
#include "zcash_context.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

// the address is limited by the proto options to 256 characters
#define ZCASH_UA_MAX_LENGTH 256
#define ZCASH_UA_MIN_JUMBLED_SIZE 48
#define ZCASH_UA_PADDING_SIZE 16
#define ZCASH_UA_TYPECODE_P2PKH 0x00
#define ZCASH_UA_TYPECODE_P2SH 0x01
#define ZCASH_UA_TYPECODE_SAPLING 0x02
#define ZCASH_UA_TYPECODE_ORCHARD 0x03
#define ZCASH_UA_TRANSPARENT_SIZE 20
#define ZCASH_UA_SHIELDED_SIZE 43

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Reads a compact size up to 0xFFFF, as used for typecodes and
 * receiver lengths.
 */
static bool read_compact_size(const uint8_t *data,
                              size_t data_len,
                              size_t *offset,
                              uint32_t *value);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool read_compact_size(const uint8_t *data,
                              size_t data_len,
                              size_t *offset,
                              uint32_t *value) {
  // "The typecode and length fields are encoded as compactSize": ZIP 316
  // section #requirements-for-both-unified-addresses-and-unified-viewing-keys.
  // Only the minimal encoding is accepted, as for other compactSize fields:
  // Zcash Protocol Spec v2026.9.1 [NU7], section 7.6 "Block Header Encoding and
  // Consensus", p.144
  if (*offset >= data_len) {
    return false;
  }
  uint8_t first = data[(*offset)++];
  if (0xFD > first) {
    *value = first;
    return true;
  }
  if (0xFD != first || *offset + 2 > data_len) {
    // larger compact sizes are never valid typecodes or receiver lengths here
    return false;
  }
  *value = data[*offset] | ((uint32_t)data[*offset + 1] << 8);
  *offset += 2;
  // the 3-byte form must not encode a value that fits in one byte
  return 0xFD <= *value;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool zcash_ua_get_orchard_receiver(const char *ua, uint8_t *d, uint8_t *pk_d) {
  // decoding of ZIP 316 section #encoding-of-unified-addresses (see header)
  char hrp[BECH32_MAX_HRP_LEN + 1] = "";
  uint8_t data[ZCASH_UA_MAX_LENGTH] = {0};
  uint8_t decoded[ZCASH_UA_MAX_LENGTH] = {0};
  size_t data_len = 0;
  size_t decoded_len = 0;

  if (NULL == ua || ZCASH_UA_MAX_LENGTH <= strnlen(ua, ZCASH_UA_MAX_LENGTH) ||
      BECH32_ENCODING_BECH32M != bech32_decode(hrp, data, &data_len, ua) ||
      0 != strcmp(hrp, ZCASH_UA_HRP) ||
      !convert_bits(decoded, &decoded_len, 8, data, data_len, 5, 0) ||
      ZCASH_UA_MIN_JUMBLED_SIZE > decoded_len) {
    return false;
  }

  // F4Jumble inverse, ZIP 316 section #jumbling
  if (!f4jumble_inv(decoded, decoded_len)) {
    return false;
  }

  // the last 16 bytes are the HRP padded with zeros
  uint8_t padding[ZCASH_UA_PADDING_SIZE] = {0};
  memcpy(padding, ZCASH_UA_HRP, strlen(ZCASH_UA_HRP));
  size_t items_len = decoded_len - ZCASH_UA_PADDING_SIZE;
  if (0 != memcmp(decoded + items_len, padding, sizeof(padding))) {
    return false;
  }

  bool has_orchard = false;
  bool has_transparent = false;
  bool has_last = false;
  uint32_t last_typecode = 0;
  size_t offset = 0;
  while (offset < items_len) {
    uint32_t typecode = 0;
    uint32_t length = 0;
    if (!read_compact_size(decoded, items_len, &offset, &typecode) ||
        !read_compact_size(decoded, items_len, &offset, &length) ||
        (has_last && typecode <= last_typecode) ||
        items_len - offset < length) {
      return false;
    }
    has_last = true;
    last_typecode = typecode;

    if (ZCASH_UA_TYPECODE_P2PKH == typecode ||
        ZCASH_UA_TYPECODE_P2SH == typecode) {
      if (has_transparent || ZCASH_UA_TRANSPARENT_SIZE != length) {
        return false;
      }
      has_transparent = true;
    } else if (ZCASH_UA_TYPECODE_SAPLING == typecode &&
               ZCASH_UA_SHIELDED_SIZE != length) {
      return false;
    } else if (ZCASH_UA_TYPECODE_ORCHARD == typecode) {
      if (ZCASH_UA_SHIELDED_SIZE != length) {
        return false;
      }
      memcpy(d, decoded + offset, ZCASH_DIVERSIFIER_SIZE);
      memcpy(pk_d, decoded + offset + ZCASH_DIVERSIFIER_SIZE, ZCASH_PK_D_SIZE);
      has_orchard = true;
    }
    offset += length;
  }
  return has_orchard;
}
