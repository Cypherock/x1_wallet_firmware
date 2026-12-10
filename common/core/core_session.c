/**
 * @author  Cypherock X1 Team
 * @brief   Definition of the session functions
 *          This file defines the functions used to create and manage the
 *          session, send authentication requests and verify the responses.
 *
 * @copyright Copyright (c) 2022 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2022 by HODL TECH PTE LTD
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
#include "core_session.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aes.h"
#include "application_startup.h"
#include "assert_conf.h"
#include "atecc_utils.h"
#include "base58.h"
#include "bignum.h"
#include "bip32.h"
#include "core.pb.h"
#include "core_api.h"
#include "curves.h"
#include "device_authentication_api.h"
#include "ecdsa.h"
#include "flash_api.h"
#include "hmac.h"
#include "logger.h"
#include "nist256p1.h"
#include "options.h"
#include "secp256k1.h"
#include "sha2.h"
#include "utils.h"
/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/
typedef struct {
  session_error_type_e type;
} session_error_t;
/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/
static session_ctx_t *session_ctx = NULL;
/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/
session_private_t CONFIDENTIAL session = {0};
session_error_t session_error;

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/
#define SET_ERROR_TYPE(x) session_error.type = x;

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Derives the server's public key from the extended public key.
 *
 * @return true if the server's public key is successfully derived.
 * @return false otherwise.
 */
static bool derive_server_public_key(uint8_t *server_verification_pub_key);

/**
 * @brief Verifies the session signature, critical for proceeding.
 */
static bool session_verify_server_signature();

/**
 * @brief Derives the session encryption and MAC keys.
 *
 * @return true if both keys are derived.
 * @return false otherwise.
 */
static bool derive_session_keys();

/**
 * @brief Generates the device key and signs the payload as part of the session
 * initialization.
 *
 * @param payload The buffer to store the payload data.
 * @return true if the device key is successfully generated.
 * @return false otherwise.
 */
static bool session_create_device_payload(uint8_t *payload);

/**
 * @brief Initiates a request by sending the device key.
 */
static void initiate_request(void);

/**
 * @brief Starts a request by processing the core message.
 *
 * @param core_msg The core message containing the request data.
 */
static void start_request(const core_msg_t *core_msg);

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/
static void session_set_defaults() {
  SET_ERROR_TYPE(SESSION_DEFAULT_ERROR);
}

static void session_handle_errors() {
  if (session_error.type == SESSION_OK) {
    return;
  }
  session_error_type_e type = session_error.type;
  LOG_ERROR("core_session_parse_start_message error_code:%d\n", type);
  switch (type) {
    case SESSION_DEFAULT_ERROR:
    case SESSION_MEMORY_ALLOCATION_ERROR:
    case SESSION_INPUT_INVALID_ERROR:
    case SESSION_KEY_GENERATION_ERROR:
    case SESSION_GET_DEVICE_ID_ERROR:
    case SESSION_DEVICE_ID_INVALID_ERROR:
    case SESSION_INVALID_STATE_ERROR:
    case SESSION_UNKNOWN_ERROR:
    case SESSION_SIGNATURE_VERIFICATION_ERROR: {
      // TODO: Update core error macros for session
      send_core_error_msg_to_host(CORE_DEVICE_SESSION_INVALID);
      core_session_clear_metadata();
    } break;

    default: {
      send_core_error_msg_to_host(CORE_DEVICE_SESSION_INVALID);
      core_session_clear_metadata();
    } break;
  }
}

static bool derive_server_public_key(uint8_t *server_verification_pub_key) {
  HDNode node = {0};
  char xpub[XPUB_SIZE] = {'\0'};

  base58_encode_check(get_card_root_xpub(),
                      FS_KEYSTORE_XPUB_LEN,
                      nist256p1_info.hasher_base58,
                      xpub,
                      XPUB_SIZE);

  // a missing or corrupt root xpub must not leave stack bytes as the key
  if (0 != hdnode_deserialize_public(
               (char *)xpub, 0x0488b21e, NIST256P1_NAME, &node, NULL) ||
      1 != hdnode_public_ckd(&node, SESSION_KEY_INDEX)) {
    return false;
  }

  memcpy(server_verification_pub_key, node.public_key, SESSION_PUB_KEY_SIZE);
  return true;
}

/// Domain labels of the session key schedule and of each message direction
static const char SESSION_KDF_LABEL[] = "Cypherock X1 session v2";
static const char SESSION_ENC_KEY_LABEL[] = "enc";
static const char SESSION_MAC_KEY_LABEL[] = "mac";
static const char SESSION_TO_SERVER_LABEL[] = "X1 session device to server";
static const char SESSION_TO_DEVICE_LABEL[] = "X1 session server to device";

static bool derive_session_keys() {
  // the ECDH x coordinate is not used as a key directly: both keys come from
  // HMAC-SHA256 over it and both ephemeral public keys, so each session's
  // keys are bound to that exchange
  uint8_t shared_x[SESSION_KEY_SIZE] = {0};
  if (ecdh_multiply(&secp256k1,
                    session.device_random_priv_key,
                    session_ctx->server.request_pointer
                        ->session_random_public,    // TODO: Update proto name
                                                    // to server_random_pub_key
                    shared_x) != 0) {
    SET_ERROR_TYPE(SESSION_KEY_GENERATION_ERROR);
    return false;
  }

  uint8_t transcript[SESSION_KEY_SIZE + 2 * SESSION_PUB_KEY_SIZE] = {0};
  memcpy(transcript, shared_x, SESSION_KEY_SIZE);
  memcpy(transcript + SESSION_KEY_SIZE,
         session.device_random_pub_key,
         SESSION_PUB_KEY_SIZE);
  memcpy(transcript + SESSION_KEY_SIZE + SESSION_PUB_KEY_SIZE,
         session_ctx->server.request_pointer->session_random_public,
         SESSION_PUB_KEY_SIZE);

  uint8_t prk[SHA256_DIGEST_LENGTH] = {0};
  hmac_sha256((const uint8_t *)SESSION_KDF_LABEL,
              sizeof(SESSION_KDF_LABEL) - 1,
              transcript,
              sizeof(transcript),
              prk);
  hmac_sha256(prk,
              sizeof(prk),
              (const uint8_t *)SESSION_ENC_KEY_LABEL,
              sizeof(SESSION_ENC_KEY_LABEL) - 1,
              session.session_enc_key);
  hmac_sha256(prk,
              sizeof(prk),
              (const uint8_t *)SESSION_MAC_KEY_LABEL,
              sizeof(SESSION_MAC_KEY_LABEL) - 1,
              session.session_mac_key);

  memzero(shared_x, sizeof(shared_x));
  memzero(transcript, sizeof(transcript));
  memzero(prk, sizeof(prk));
  return true;
}

/// HMAC-SHA256(mac key, label || iv || ciphertext)
static void session_compute_mac(const char *label,
                                size_t label_len,
                                const uint8_t *iv_and_ciphertext,
                                size_t size,
                                uint8_t *mac) {
  HMAC_SHA256_CTX ctx = {0};
  hmac_sha256_Init(&ctx, session.session_mac_key, SESSION_KEY_SIZE);
  hmac_sha256_Update(&ctx, (const uint8_t *)label, label_len);
  hmac_sha256_Update(&ctx, iv_and_ciphertext, size);
  hmac_sha256_Final(&ctx, mac);
}

static bool session_mac_equal(const uint8_t *a, const uint8_t *b) {
  uint8_t diff = 0;
  for (size_t i = 0; i < SESSION_MAC_SIZE; i++) {
    diff |= a[i] ^ b[i];
  }
  return 0 == diff;
}

static bool session_create_device_payload(uint8_t *payload) {
  // randomly generate private key
  random_generate(session_ctx->device.random_priv_key, SESSION_PRIV_KEY_SIZE);
  ecdsa_get_public_key33(&secp256k1,
                         session_ctx->device.random_priv_key,
                         session_ctx->device.random_pub_key);
  uint32_t offset = 0;
  // append device_pub_key
  memcpy(payload + offset,
         session_ctx->device.random_pub_key,
         SESSION_PUB_KEY_SIZE);
  offset += SESSION_PUB_KEY_SIZE;
  // TODO: standardize simulator handling for hardware specific functionality
  if (get_device_serial() != 0) {
    SET_ERROR_TYPE(SESSION_GET_DEVICE_ID_ERROR);
    return false;
  }
  memcpy(session_ctx->device.device_id,
         atecc_data.device_serial,
         DEVICE_SERIAL_SIZE);
  // append device_id
  memcpy(payload + offset, session_ctx->device.device_id, DEVICE_SERIAL_SIZE);
  offset += DEVICE_SERIAL_SIZE;
  // sign payload
  uint8_t hash[SHA256_DIGEST_LENGTH] = {0};
  sha256_Raw(payload, offset, hash);
  auth_data_t signed_data = atecc_sign(hash);
  // append signature
  memcpy(payload + offset, signed_data.signature, SIGNATURE_SIZE);
  offset += SIGNATURE_SIZE;
  // append posfix1
  memcpy(payload + offset, signed_data.postfix1, POSTFIX1_SIZE);
  offset += POSTFIX1_SIZE;
  // append posfix2
  memcpy(payload + offset, signed_data.postfix2, POSTFIX2_SIZE);
  return true;
}

static void initiate_request(void) {
  uint8_t payload[SESSION_PUB_KEY_SIZE + DEVICE_SERIAL_SIZE + SIGNATURE_SIZE +
                  POSTFIX1_SIZE + POSTFIX2_SIZE] = {0};
  if (session_create_device_payload(payload)) {
    SET_ERROR_TYPE(SESSION_OK);
    send_core_session_start_response_to_host(payload);
    // populate private variables
    memcpy(
        session.device_id, session_ctx->device.device_id, DEVICE_SERIAL_SIZE);
    memcpy(session.device_random_priv_key,
           session_ctx->device.random_priv_key,
           SESSION_PRIV_KEY_SIZE);
    memcpy(session.device_random_pub_key,
           session_ctx->device.random_pub_key,
           SESSION_PUB_KEY_SIZE);
    // indicate wait for server pub key
    session.state = SESSION_AWAIT;
  }
}

static bool session_verify_server_signature() {
  // create payload for verification
  uint8_t server_message_payload[SESSION_PUB_KEY_SIZE + SESSION_AGE_SIZE +
                                 DEVICE_SERIAL_SIZE +
                                 SESSION_SERVER_SIGNATURE_SIZE];
  uint32_t offset = 0;
  memcpy(server_message_payload,
         session_ctx->server.request_pointer->session_random_public,
         SESSION_PUB_KEY_SIZE);
  offset += SESSION_PUB_KEY_SIZE;
  write_be(server_message_payload + offset,
           session_ctx->server.request_pointer->session_age);
  offset += SESSION_AGE_SIZE;
  memcpy(server_message_payload + offset,
         session_ctx->server.request_pointer->device_id,
         DEVICE_SERIAL_SIZE);
  offset += DEVICE_SERIAL_SIZE;
  memcpy(server_message_payload + offset,
         session_ctx->server.request_pointer->signature,
         SESSION_SERVER_SIGNATURE_SIZE);
  // Verify Device ID
  if (memcmp(session.device_id,
             session_ctx->server.request_pointer->device_id,
             DEVICE_SERIAL_SIZE) != 0) {
    SET_ERROR_TYPE(SESSION_DEVICE_ID_INVALID_ERROR);
    return false;
  }
  // derive verification pub key
  uint8_t server_verification_pub_key[SESSION_PUB_KEY_SIZE] = {0};
  if (!derive_server_public_key(server_verification_pub_key)) {
    SET_ERROR_TYPE(SESSION_SIGNATURE_VERIFICATION_ERROR);
    return false;
  }
  uint8_t hash[SHA256_DIGEST_LENGTH] = {0};
  sha256_Raw(server_message_payload, offset, hash);
  // verified twice so that one skipped compare can not accept a signature
  volatile int verify_status =
      ecdsa_verify_digest(&nist256p1,
                          server_verification_pub_key,
                          server_message_payload + offset,
                          hash);
  if (0 != verify_status) {
    SET_ERROR_TYPE(SESSION_SIGNATURE_VERIFICATION_ERROR);
    return false;
  }
  verify_status = ecdsa_verify_digest(&nist256p1,
                                      server_verification_pub_key,
                                      server_message_payload + offset,
                                      hash);
  if (0 != verify_status) {
    SET_ERROR_TYPE(SESSION_SIGNATURE_VERIFICATION_ERROR);
    return false;
  }

  return true;
}

static void start_request(const core_msg_t *core_msg) {
  ASSERT(core_msg != NULL);
  if (session.state !=
      SESSION_AWAIT) {    ///< Device keys must have been generated to proceed
                          ///< with session start request
    SET_ERROR_TYPE(SESSION_INVALID_STATE_ERROR);
    return;
  }
  session_ctx->server.request_pointer = &core_msg->session_start.request.start;
  if (session_verify_server_signature() && derive_session_keys()) {
    SET_ERROR_TYPE(SESSION_OK);
    // indicate session is live
    session.state = SESSION_LIVE;
    send_core_session_start_ack_to_host();
  }
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void core_session_clear_metadata() {
  memzero(&session, sizeof(session_private_t));
  session.state = SESSION_INIT;
}

session_error_type_e core_session_parse_start_message(
    const core_msg_t *core_msg) {
  session_set_defaults();
  size_t request_type = core_msg->session_start.request.which_request;
  session_ctx = (session_ctx_t *)malloc(sizeof(session_ctx_t));
  if (session_ctx == NULL) {
    SET_ERROR_TYPE(SESSION_MEMORY_ALLOCATION_ERROR);
    session_handle_errors();
    ASSERT(session_ctx != NULL);
  }
  switch (request_type) {
    case CORE_SESSION_START_REQUEST_INITIATE_TAG: {
      initiate_request();
    } break;

    case CORE_SESSION_START_REQUEST_START_TAG: {
      start_request(core_msg);
    } break;

    default:
      SET_ERROR_TYPE(SESSION_UNKNOWN_ERROR);
      break;
  }
  memzero(session_ctx, sizeof(session_ctx_t));
  free(session_ctx);
  session_handle_errors();
  return session_error.type;
}

session_error_type_e session_aes_encrypt(uint8_t *InOut_data,
                                         uint16_t *len,
                                         size_t capacity) {
  ASSERT(InOut_data != NULL);
  ASSERT(len != NULL);
  if (session.state != SESSION_LIVE) {
    LOG_ERROR("session_aes_encrypt error_code:%d\n",
              SESSION_INVALID_STATE_ERROR);
    return SESSION_INVALID_STATE_ERROR;
  }

  const size_t size = *len;
  // PKCS#7: always 1 to 16 bytes of padding
  const size_t padded_size = (size / AES_BLOCK_SIZE + 1) * AES_BLOCK_SIZE;
  const size_t out_size = SESSION_IV_SIZE + padded_size + SESSION_MAC_SIZE;
  if (out_size > capacity || out_size > UINT16_MAX) {
    LOG_ERROR("session_aes_encrypt error_code:%d\n", SESSION_ENCRYPTION_ERROR);
    return SESSION_ENCRYPTION_ERROR;
  }

  uint8_t *payload = malloc(padded_size);
  if (NULL == payload) {
    return SESSION_ENCRYPTION_ERROR;
  }
  memcpy(payload, InOut_data, size);
  memset(payload + size, (int)(padded_size - size), padded_size - size);
  memzero(InOut_data, size);

  // a fresh random IV for every message
  uint8_t iv[SESSION_IV_SIZE] = {0};
  random_generate(iv, sizeof(iv));
  memcpy(InOut_data, iv, sizeof(iv));

  session_error_type_e status = SESSION_ENCRYPTION_ERROR;
  aes_encrypt_ctx ctx = {0};
  if (EXIT_SUCCESS == aes_encrypt_key256(session.session_enc_key, &ctx) &&
      EXIT_SUCCESS ==
          aes_cbc_encrypt(
              payload, InOut_data + SESSION_IV_SIZE, padded_size, iv, &ctx)) {
    session_compute_mac(SESSION_TO_SERVER_LABEL,
                        sizeof(SESSION_TO_SERVER_LABEL) - 1,
                        InOut_data,
                        SESSION_IV_SIZE + padded_size,
                        InOut_data + SESSION_IV_SIZE + padded_size);
    *len = (uint16_t)out_size;
    status = SESSION_ENCRYPTION_OK;
  } else {
    LOG_ERROR("session_aes_encrypt error_code:%d\n", SESSION_ENCRYPTION_ERROR);
    memzero(InOut_data, out_size);
  }

  memzero(&ctx, sizeof(ctx));
  memzero(payload, padded_size);
  free(payload);
  return status;
}

session_error_type_e session_aes_decrypt(uint8_t *InOut_data, uint16_t *len) {
  ASSERT(InOut_data != NULL);
  ASSERT(len != NULL);
  if (session.state != SESSION_LIVE) {
    LOG_ERROR("session_aes_decrypt error_code:%d\n",
              SESSION_INVALID_STATE_ERROR);
    return SESSION_INVALID_STATE_ERROR;
  }

  const size_t size = *len;
  if (size < SESSION_IV_SIZE + AES_BLOCK_SIZE + SESSION_MAC_SIZE ||
      0 != (size - SESSION_IV_SIZE - SESSION_MAC_SIZE) % AES_BLOCK_SIZE) {
    LOG_ERROR("session_aes_decrypt error_code:%d\n", SESSION_DECRYPTION_ERROR);
    return SESSION_DECRYPTION_ERROR;
  }
  const size_t cipher_size = size - SESSION_IV_SIZE - SESSION_MAC_SIZE;

  // nothing is decrypted before the message is authenticated
  uint8_t mac[SESSION_MAC_SIZE] = {0};
  session_compute_mac(SESSION_TO_DEVICE_LABEL,
                      sizeof(SESSION_TO_DEVICE_LABEL) - 1,
                      InOut_data,
                      SESSION_IV_SIZE + cipher_size,
                      mac);
  if (!session_mac_equal(mac, InOut_data + SESSION_IV_SIZE + cipher_size)) {
    LOG_ERROR("session_aes_decrypt error_code:%d\n", SESSION_DECRYPTION_ERROR);
    return SESSION_DECRYPTION_ERROR;
  }

  uint8_t *plain = malloc(cipher_size);
  if (NULL == plain) {
    return SESSION_DECRYPTION_ERROR;
  }
  uint8_t iv[SESSION_IV_SIZE] = {0};
  memcpy(iv, InOut_data, sizeof(iv));

  session_error_type_e status = SESSION_DECRYPTION_ERROR;
  aes_decrypt_ctx ctx = {0};
  if (EXIT_SUCCESS == aes_decrypt_key256(session.session_enc_key, &ctx) &&
      EXIT_SUCCESS ==
          aes_cbc_decrypt(
              InOut_data + SESSION_IV_SIZE, plain, cipher_size, iv, &ctx)) {
    uint8_t pad = plain[cipher_size - 1];
    bool pad_ok = 0 < pad && AES_BLOCK_SIZE >= pad;
    for (size_t i = 0; pad_ok && i < pad; i++) {
      pad_ok = (plain[cipher_size - 1 - i] == pad);
    }
    if (pad_ok) {
      memzero(InOut_data, size);
      memcpy(InOut_data, plain, cipher_size - pad);
      *len = (uint16_t)(cipher_size - pad);
      status = SESSION_DECRYPTION_OK;
    }
  }
  if (SESSION_DECRYPTION_OK != status) {
    LOG_ERROR("session_aes_decrypt error_code:%d\n", SESSION_DECRYPTION_ERROR);
  }

  memzero(&ctx, sizeof(ctx));
  memzero(plain, cipher_size);
  free(plain);
  return status;
}
