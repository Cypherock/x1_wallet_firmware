/**
 * @file    zcash_script.c
 * @author  Cypherock X1 Team
 * @brief   Zcash transparent script helpers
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

#include "zcash_script.h"

#include <string.h>

#include "base58.h"
#include "hasher.h"
#include "ripemd160.h"
#include "zcash_context.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define ZCASH_SHORT_PUB_KEY_SIZE 33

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

btc_script_type_e zcash_get_script_type(const uint8_t *script,
                                        size_t script_len) {
  if (true == btc_is_p2pkh(script, script_len)) {
    return SCRIPT_TYPE_P2PKH;
  }

  if (true == btc_is_p2sh(script, script_len)) {
    return SCRIPT_TYPE_P2SH;
  }

  // unknown/non-standard, or not supported by Zcash transparent
  return SCRIPT_TYPE_NONSTANDARD;
}

int zcash_get_script_pub_address(const uint8_t *script,
                                 size_t script_len,
                                 char *addr,
                                 int out_len) {
  // t1 (P2PKH) and t3 (P2SH) prefixes: Zcash Protocol Spec v2026.9.1 [NU7],
  // section 5.6.1.1 "Transparent Addresses", p.120
  btc_script_type_e type = zcash_get_script_type(script, script_len);
  int status = -3;

  switch (type) {
    case SCRIPT_TYPE_P2PKH:
    case SCRIPT_TYPE_P2SH: {
      uint8_t raw_addr[22] = {0};
      int offset = (SCRIPT_TYPE_P2PKH == type) ? 3 : 2;
      uint16_t version = (SCRIPT_TYPE_P2PKH == type) ? ZCASH_P2PKH_ADDR_VER
                                                     : ZCASH_P2SH_ADDR_VER;
      // Zcash transparent addresses have a 2-byte big-endian prefix
      raw_addr[0] = version >> 8;
      raw_addr[1] = version & 0xFF;
      memcpy(&raw_addr[2], &script[offset], 20);
      status =
          base58_encode_check(raw_addr, 22, HASHER_SHA2D, addr, out_len - 1);
      // base58_encode_check returns the size with the NUL, or 0 on failure
      status = (0 == status) ? -3 : status - 1;
      break;
    }

    case SCRIPT_TYPE_NONSTANDARD:
    default:
      status = -2;
      break;
  }
  if (status >= 0) {
    addr[status] = '\0';
  }
  return status;
}

bool zcash_check_script_address(const uint8_t *script,
                                size_t script_len,
                                const uint8_t *public_key) {
  if (NULL == public_key || NULL == script) {
    return false;
  }

  uint8_t digest[HASHER_DIGEST_LENGTH] = {0};
  if (SCRIPT_TYPE_P2PKH != zcash_get_script_type(script, script_len)) {
    // allow only p2pkh for change output
    return false;
  }

  hasher_Raw(HASHER_SHA2_RIPEMD, public_key, ZCASH_SHORT_PUB_KEY_SIZE, digest);
  return (memcmp(digest, &script[3], RIPEMD160_DIGEST_LENGTH) == 0);
}
