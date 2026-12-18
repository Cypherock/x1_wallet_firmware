/**
 * @file    inheritance_message.c
 * @author  Cypherock X1 Team
 * @brief   Format of an inheritance message before card encryption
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

#include "inheritance_message.h"

#include <string.h>

#include "memzero.h"
#include "sha2.h"
#include "utils.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

/// First byte of the current format; the earlier format starts with its tag,
/// 0x00 or 0xFF, and UTF-8 text never contains 0xFD to 0xFF
#define MESSAGE_MAGIC 0xFE
#define MESSAGE_VERSION 0x02
#define MESSAGE_NONCE_SIZE 4
#define MESSAGE_HEADER_SIZE (2 + MESSAGE_NONCE_SIZE)
/// tag (1) + length (2)
#define MESSAGE_TLV_HEADER_SIZE 3
/// Marks the hash that closes a message
#define MESSAGE_CHECK_MARKER 0xFD
#define MESSAGE_CHECK_SIZE (1 + SHA256_DIGEST_LENGTH)

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

static const char MESSAGE_CHECK_LABEL[] = "Cypherock X1 inheritance message v2";

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void message_check_hash(const uint8_t *message,
                               uint16_t size,
                               uint8_t *hash) {
  SHA256_CTX ctx = {0};
  sha256_Init(&ctx);
  sha256_Update(&ctx,
                (const uint8_t *)MESSAGE_CHECK_LABEL,
                sizeof(MESSAGE_CHECK_LABEL) - 1);
  sha256_Update(&ctx, message, size);
  sha256_Final(&ctx, hash);
}

/// Well formed UTF-8 as defined by RFC 3629
static bool is_valid_utf8(const uint8_t *data, uint16_t length) {
  uint16_t i = 0;
  while (i < length) {
    uint8_t c = data[i];
    uint8_t extra = 0;
    uint8_t min_second = 0x80, max_second = 0xBF;
    if (c < 0x80) {
      i++;
      continue;
    } else if (c >= 0xC2 && c <= 0xDF) {
      extra = 1;
    } else if (c >= 0xE0 && c <= 0xEF) {
      extra = 2;
      if (0xE0 == c) {
        min_second = 0xA0;    // no overlong forms
      } else if (0xED == c) {
        max_second = 0x9F;    // no surrogates
      }
    } else if (c >= 0xF0 && c <= 0xF4) {
      extra = 3;
      if (0xF0 == c) {
        min_second = 0x90;
      } else if (0xF4 == c) {
        max_second = 0x8F;    // nothing above U+10FFFF
      }
    } else {
      return false;
    }
    if ((uint32_t)i + extra >= length) {
      return false;
    }
    if (data[i + 1] < min_second || data[i + 1] > max_second) {
      return false;
    }
    for (uint8_t k = 2; k <= extra; k++) {
      if (data[i + k] < 0x80 || data[i + k] > 0xBF) {
        return false;
      }
    }
    i += extra + 1;
  }
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool inheritance_message_build(uint8_t tag,
                               const uint8_t *data,
                               uint16_t length,
                               uint8_t *out,
                               uint16_t out_size,
                               uint16_t *out_len) {
  const uint32_t total = MESSAGE_HEADER_SIZE + MESSAGE_TLV_HEADER_SIZE +
                         (uint32_t)length + MESSAGE_CHECK_SIZE;
  if (NULL == out || NULL == out_len || (NULL == data && 0 < length) ||
      INHERITANCE_MESSAGE_DATA_MAX < length || out_size < total) {
    return false;
  }

  uint16_t offset = 0;
  out[offset++] = MESSAGE_MAGIC;
  out[offset++] = MESSAGE_VERSION;
  // random per message, so equal messages encrypt differently and no block
  // of one message can be predicted from another
  random_generate(out + offset, MESSAGE_NONCE_SIZE);
  offset += MESSAGE_NONCE_SIZE;
  out[offset++] = tag;
  out[offset++] = (uint8_t)(length >> 8);
  out[offset++] = (uint8_t)length;
  if (0 < length) {
    memcpy(out + offset, data, length);
  }
  offset += length;

  out[offset] = MESSAGE_CHECK_MARKER;
  message_check_hash(out, offset, out + offset + 1);
  offset += MESSAGE_CHECK_SIZE;

  *out_len = offset;
  return true;
}

bool inheritance_message_parse(const uint8_t *plain,
                               uint16_t size,
                               uint8_t *tag,
                               const uint8_t **data,
                               uint16_t *length) {
  if (NULL == plain || NULL == tag || NULL == data || NULL == length ||
      0 == size) {
    return false;
  }

  if (MESSAGE_MAGIC != plain[0]) {
    // earlier format: tag || length || data, nothing else
    if (MESSAGE_TLV_HEADER_SIZE > size) {
      return false;
    }
    uint16_t len = (uint16_t)((plain[1] << 8) | plain[2]);
    if ((uint32_t)MESSAGE_TLV_HEADER_SIZE + len != size ||
        !is_valid_utf8(plain + MESSAGE_TLV_HEADER_SIZE, len)) {
      return false;
    }
    *tag = plain[0];
    *data = plain + MESSAGE_TLV_HEADER_SIZE;
    *length = len;
    return true;
  }

  const uint16_t tlv_offset = MESSAGE_HEADER_SIZE;
  if ((uint32_t)tlv_offset + MESSAGE_TLV_HEADER_SIZE + MESSAGE_CHECK_SIZE >
          size ||
      MESSAGE_VERSION != plain[1]) {
    return false;
  }
  uint16_t len =
      (uint16_t)((plain[tlv_offset + 1] << 8) | plain[tlv_offset + 2]);
  const uint32_t check_offset =
      (uint32_t)tlv_offset + MESSAGE_TLV_HEADER_SIZE + len;
  if (check_offset + MESSAGE_CHECK_SIZE != size ||
      MESSAGE_CHECK_MARKER != plain[check_offset]) {
    return false;
  }

  uint8_t hash[SHA256_DIGEST_LENGTH] = {0};
  message_check_hash(plain, (uint16_t)check_offset, hash);
  uint8_t diff = 0;
  for (size_t i = 0; i < sizeof(hash); i++) {
    diff |= hash[i] ^ plain[check_offset + 1 + i];
  }
  memzero(hash, sizeof(hash));
  if (0 != diff) {
    return false;
  }

  *tag = plain[tlv_offset];
  *data = plain + tlv_offset + MESSAGE_TLV_HEADER_SIZE;
  *length = len;
  return true;
}
