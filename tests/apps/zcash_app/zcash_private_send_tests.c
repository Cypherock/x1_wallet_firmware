/**
 * @file    zcash_private_send_tests.c
 * @author  Cypherock X1 Team
 * @brief   Unit tests for a Zcash send inside the exchange Private Send flow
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

#include <string.h>

#include "base58.h"
#include "bip32.h"
#include "composable_app_queue.h"
#include "core_session.h"
#include "core_shared_context.h"
#include "curves.h"
#include "ecdsa.h"
#include "exchange_main.h"
#include "exchange_priv.h"
#include "memzero.h"
#include "nist256p1.h"
#include "sec_flash_priv.h"
#include "sha2.h"
#include "status_api.h"
#include "unity_fixture.h"
#include "usb_api.h"
#include "usb_api_priv.h"
#include "utils.h"
#include "zcash_main.h"
#include "zcash_script.h"

// deposit address of zcash_script_p2pkh_mainnet_address
static const char *deposit_taddr = "t1Mx47GPGMVZjs7NB3oTeSQXnnMe1brE7ce";
static const char *deposit_script =
    "76a9142cb7f4bf3b382616079c702b01a24ad66abb88c188ac";
// Ironwood UA from zcash_note_tests.c
static const char *deposit_ua =
    "u1u4zdvtcrjt4cnffw3shrx440754g0mhr4a7fenck686tfr6"
    "rdqy9wu5v39ydpgm4ut37qnlh9"
    "kpw9fsp8wcwyu2y2r5stjhj0qwfnmrq";

static uint8_t wallet_a[32] = {0};
static uint8_t wallet_b[32] = {0};
static uint8_t saved_card_root_xpub[FS_KEYSTORE_XPUB_LEN] = {0};
// stands in for the server communication key (child SESSION_KEY_INDEX)
static HDNode server_node = {0};

// the applet id the code reads back with get_applet_id()
static void set_applet_id(uint8_t applet_id) {
  const uint8_t core_msg[] = {0x0a, 0x02, 0x08, applet_id};
  usb_event_t evt = {0};
  usb_set_event(sizeof(core_msg), core_msg, 0, NULL);
  usb_get_event(&evt);
}

static void server_sign(const char *address, uint8_t *sig) {
  uint8_t hash[SHA256_DIGEST_LENGTH] = {0};
  sha256_Raw((const uint8_t *)address, strlen(address), hash);
  TEST_ASSERT_EQUAL(
      0,
      ecdsa_sign_digest(
          &nist256p1, server_node.private_key, hash, sig, NULL, NULL));
}

// runs the exchange half of a private send that spends from `from_wallet`
// and leaves the server signature over `deposit` for the zcash send step
static void run_private_send_exchange_steps(const uint8_t *from_wallet,
                                            const char *deposit) {
  exchange_query_t query = {0};

  set_applet_id(get_exchange_app_desc()->id);
  query.which_request = EXCHANGE_QUERY_INITIATE_FLOW_TAG;
  query.initiate_flow.which_request =
      EXCHANGE_INITIATE_FLOW_REQUEST_INITIATE_PRIVATE_SEND_TAG;
  query.initiate_flow.initiate_private_send.has_from = true;
  query.initiate_flow.initiate_private_send.from.applet_id =
      get_zcash_app_desc()->id;
  memcpy(query.initiate_flow.initiate_private_send.from.wallet_id,
         from_wallet,
         32);
  exchange_initiate_private_send(&query);
  TEST_ASSERT_TRUE(exchange_is_private_send_flow());

  // attest needs a user confirm, so consume its queue entry directly, as
  // exchange_attest_recipient() does when its flow ends
  caq_node_data_t attest = {.applet_id = get_exchange_app_desc()->id};
  memzero(attest.params, sizeof(attest.params));
  attest.params[0] = EXCHANGE_FLOW_TAG_ATTEST;
  TEST_ASSERT_TRUE(exchange_app_validate_caq(attest));
  exchange_app_complete_caq();

  memzero(&query, sizeof(query));
  query.which_request = EXCHANGE_QUERY_GET_SIGNATURE_TAG;
  query.get_signature.which_request =
      EXCHANGE_GET_SIGNATURE_REQUEST_INITIATE_TAG;
  exchange_get_signature(&query);

  memzero(&query, sizeof(query));
  query.which_request = EXCHANGE_QUERY_STORE_SIGNATURE_TAG;
  query.store_signature.which_request =
      EXCHANGE_STORE_SIGNATURE_REQUEST_INITIATE_TAG;
  server_sign(deposit, query.store_signature.initiate.signature);
  exchange_store_signature(&query);
}

// the queue check zcash_txn.c runs when the zcash sign txn flow starts
static bool zcash_send_step(const uint8_t *wallet_id) {
  set_applet_id(get_zcash_app_desc()->id);
  caq_node_data_t data = {.applet_id = get_applet_id()};
  memzero(data.params, sizeof(data.params));
  memcpy(data.params, wallet_id, 32);
  data.params[32] = EXCHANGE_FLOW_TAG_SEND;
  return exchange_app_validate_caq(data);
}

TEST_GROUP(zcash_private_send_test);

TEST_SETUP(zcash_private_send_test) {
  const uint8_t seed[32] = {0x5a, 0x63, 0x61, 0x73, 0x68};
  char xpub[XPUB_SIZE] = "";
  uint8_t raw_xpub[FS_KEYSTORE_XPUB_LEN] = {0};
  HDNode root = {0};

  static bool caq_ready = false;

  memset(wallet_a, 0xa1, sizeof(wallet_a));
  memset(wallet_b, 0xb2, sizeof(wallet_b));
  // src/main.c creates the queue on the device; the test binary does not
  if (!caq_ready) {
    caq_init();
    caq_ready = true;
  }
  caq_clear();
  exchange_reset_flow_type();
  core_clear_shared_context();

  // card root xpub whose child 0 key the test holds, as the server would
  TEST_ASSERT_EQUAL(
      1, hdnode_from_seed(seed, sizeof(seed), NIST256P1_NAME, &root));
  hdnode_fill_public_key(&root);
  TEST_ASSERT_TRUE(
      0 < hdnode_serialize_public(&root, 0, 0x0488b21e, xpub, sizeof(xpub)));
  TEST_ASSERT_EQUAL(
      FS_KEYSTORE_XPUB_LEN,
      base58_decode_check(
          xpub, nist256p1_info.hasher_base58, raw_xpub, sizeof(raw_xpub)));
  memcpy(&server_node, &root, sizeof(root));
  TEST_ASSERT_EQUAL(1, hdnode_private_ckd(&server_node, SESSION_KEY_INDEX));

  get_flash_perm_instance();
  memcpy(saved_card_root_xpub,
         flash_perm_instance.permKeyData.ext_keys.card_root_xpub,
         FS_KEYSTORE_XPUB_LEN);
  memcpy(flash_perm_instance.permKeyData.ext_keys.card_root_xpub,
         raw_xpub,
         FS_KEYSTORE_XPUB_LEN);
  memzero(&root, sizeof(root));
}

TEST_TEAR_DOWN(zcash_private_send_test) {
  memcpy(flash_perm_instance.permKeyData.ext_keys.card_root_xpub,
         saved_card_root_xpub,
         FS_KEYSTORE_XPUB_LEN);
  memzero(&server_node, sizeof(server_node));
  caq_clear();
  exchange_reset_flow_type();
  core_clear_shared_context();
  usb_clear_event();
}

TEST(zcash_private_send_test, zcash_private_send_transparent_deposit) {
  uint8_t script[25] = {0};
  char address[100] = "";

  run_private_send_exchange_steps(wallet_a, deposit_taddr);
  TEST_ASSERT_TRUE(zcash_send_step(wallet_a));

  // the device shows and checks the address it builds from the output script
  hex_string_to_byte_array(deposit_script, 50, script);
  TEST_ASSERT_TRUE(0 < zcash_get_script_pub_address(
                           script, sizeof(script), address, sizeof(address)));
  TEST_ASSERT_TRUE(
      exchange_validate_stored_signature(address, sizeof(address)));

  // the send step stays queued until zcash_sign_transaction() completes
  TEST_ASSERT_FALSE(caq_is_empty());
  exchange_app_complete_caq();
  TEST_ASSERT_TRUE(caq_is_empty());
}

TEST(zcash_private_send_test, zcash_private_send_ironwood_deposit) {
  char address[256] = "";

  run_private_send_exchange_steps(wallet_a, deposit_ua);
  TEST_ASSERT_TRUE(zcash_send_step(wallet_a));

  strncpy(address, deposit_ua, sizeof(address) - 1);
  TEST_ASSERT_TRUE(
      exchange_validate_stored_signature(address, sizeof(address)));
}

TEST(zcash_private_send_test, zcash_private_send_other_address_rejected) {
  char address[256] = "";

  run_private_send_exchange_steps(wallet_a, deposit_taddr);
  TEST_ASSERT_TRUE(zcash_send_step(wallet_a));

  // host swaps the deposit for another receiver after the server signed
  strncpy(address, deposit_ua, sizeof(address) - 1);
  TEST_ASSERT_FALSE(
      exchange_validate_stored_signature(address, sizeof(address)));
}

TEST(zcash_private_send_test, zcash_private_send_signature_single_use) {
  char address[100] = "";

  run_private_send_exchange_steps(wallet_a, deposit_taddr);
  TEST_ASSERT_TRUE(zcash_send_step(wallet_a));

  strncpy(address, deposit_taddr, sizeof(address) - 1);
  TEST_ASSERT_TRUE(
      exchange_validate_stored_signature(address, sizeof(address)));
  // a second receiver in the same txn finds no signature
  TEST_ASSERT_FALSE(
      exchange_validate_stored_signature(address, sizeof(address)));
}

TEST(zcash_private_send_test, zcash_private_send_other_wallet_rejected) {
  run_private_send_exchange_steps(wallet_a, deposit_taddr);
  // sign txn started for a wallet the flow was not initiated with
  TEST_ASSERT_FALSE(zcash_send_step(wallet_b));
}
