/**
 * @file    exchange_chain_map.c
 * @author  Cypherock X1 Team
 * @brief   Maps Private Send chain names to the app that handles them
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

#include "exchange_chain_map.h"

#include <stddef.h>
#include <string.h>

#include "app_registry.h"
#include "arbitrum_app.h"
#include "avalanche_app.h"
#include "base_app.h"
#include "bsc_app.h"
#include "btc_app.h"
#include "canton_main.h"
#include "constellation_main.h"
#include "dash_app.h"
#include "doge_app.h"
#include "eth_app.h"
#include "fantom_app.h"
#include "hyperliquid_app.h"
#include "icp_main.h"
#include "ltc_app.h"
#include "near_main.h"
#include "optimism_app.h"
#include "polygon_app.h"
#include "sia_main.h"
#include "solana_main.h"
#include "starknet_main.h"
#include "stellar_main.h"
#include "tron_main.h"
#include "xrp_main.h"

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

typedef struct {
  const char *chain;
  const cy_app_desc_t *(*get_desc)(void);
} chain_app_entry_t;

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

// Chains that Private Send can attest.
static const chain_app_entry_t CHAIN_APP_MAP[] = {
    {"bitcoin", get_btc_app_desc},
    {"litecoin", get_ltc_app_desc},
    {"dogecoin", get_doge_app_desc},
    {"dash", get_dash_app_desc},
    {"ethereum", get_eth_app_desc},
    {"polygon", get_polygon_app_desc},
    {"binance", get_bsc_app_desc},
    {"avalanche", get_avalanche_app_desc},
    {"optimism", get_optimism_app_desc},
    {"arbitrum", get_arbitrum_app_desc},
    {"base", get_base_app_desc},
    {"hyperliquid", get_hyperliquid_app_desc},
    {"solana", get_solana_app_desc},
    {"tron", get_tron_app_desc},
    {"stellar", get_stellar_app_desc},
    {"xrp", get_xrp_app_desc},
    {"icp", get_icp_app_desc},
    {"canton", get_canton_app_desc},
    {"sia", get_sia_app_desc},
    {"near", get_near_app_desc},
    {"starknet", get_starknet_app_desc},
    {"constellation", get_constellation_app_desc},
    {"fantom", get_fantom_app_desc},
};

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool exchange_validate_chain_applet(const char *chain, uint32_t applet_id) {
  for (size_t i = 0; i < sizeof(CHAIN_APP_MAP) / sizeof(CHAIN_APP_MAP[0]);
       i++) {
    if (strcmp(chain, CHAIN_APP_MAP[i].chain) == 0) {
      return CHAIN_APP_MAP[i].get_desc()->id == applet_id;
    }
  }
  return false;
}
