/**
 * @file    zcash_helpers.c
 * @author  Cypherock X1 Team
 * @brief   Utilities specific to Zcash chain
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

#include "zcash_helpers.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "coin_utils.h"
#include "flash_config.h"
#include "utils.h"
#include "zcash_context.h"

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

bool zcash_generate_xpub(const uint32_t *path,
                         const size_t path_length,
                         const char *curve,
                         const uint8_t *seed,
                         const uint32_t version,
                         char *str) {
  // the account xpub m/44'/133'/account' is the transparent account key of ZIP
  // 316 section #encoding-of-unified-full-incoming-viewing-keys (see header)
  uint32_t fingerprint = 0x0;
  HDNode t_node = {0};
  bool status = true;

  status &=
      derive_hdnode_from_path(path, path_length - 1, curve, seed, &t_node);
  fingerprint = hdnode_fingerprint(&t_node);
  if (0 == hdnode_private_ckd(&t_node, path[path_length - 1])) {
    // hdnode_private_ckd returns 1 when the derivation succeeds
    status &= false;
  }
  hdnode_fill_public_key(&t_node);
  if (0 ==
      hdnode_serialize_public(&t_node, fingerprint, version, str, XPUB_SIZE)) {
    status &= false;
  }
  memzero(&t_node, sizeof(HDNode));
  return status;
}

bool zcash_derivation_path_guard(const uint32_t *path, uint32_t depth) {
  // m/44'/coin_type'/account'/change/index: ZIP 32 section #key-path-levels
  // and ZIP 316 section #encoding-of-unified-full-incoming-viewing-keys (see
  // header)
  bool status = false;
  if (ZCASH_ACC_XPUB_DEPTH != depth && ZCASH_ACC_ADDR_DEPTH != depth) {
    return status;
  }
  status = true;

  // common checks for xpub/account and address nodes
  if (ZCASH_PURPOSE_INDEX != path[0]) {
    // unsupported purpose index
    status = false;
  }
  if (ZCASH_COIN_INDEX != path[1] || is_non_hardened(path[2])) {
    // coin index or account hardness mismatch
    status = false;
  }

  if (ZCASH_ACC_ADDR_DEPTH == depth) {
    // address node specific checks
    if (is_hardened(path[3]) || is_hardened(path[4])) {
      // change or address index must be non-hardened
      status = false;
    }
    if (0 != path[3] && 1 != path[3]) {
      // invalid change address
      status = false;
    }
  }
  return status;
}

void zcash_format_value(const uint64_t value_in_zat,
                        char *msg,
                        const size_t msg_len) {
  uint8_t precision =
      get_floating_precision(value_in_zat, ZCASH_ZATOSHI_PER_ZEC);
  double value_in_zec = 1.0 * value_in_zat / (ZCASH_ZATOSHI_PER_ZEC);
  snprintf(msg, msg_len, "%0.*f %s", precision, value_in_zec, ZCASH_LUNIT);
}

size_t zcash_get_address(const HDNode *node, char *address) {
  // P2PKH t-address: Zcash Protocol Spec v2026.9.1 [NU7], section 5.6.1.1
  // "Transparent Addresses", p.120
  // hdnode_get_address takes the full version, 2-byte prefix works as is
  hdnode_get_address(
      (HDNode *)node, ZCASH_P2PKH_ADDR_VER, address, ZCASH_ADDRESS_SIZE);
  return strnlen(address, ZCASH_ADDRESS_SIZE);
}
