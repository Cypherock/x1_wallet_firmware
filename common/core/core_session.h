/**
 * @author  Cypherock X1 Team
 * @brief   Header file containing the session functions
 *          This file declares the functions used to create and manage the
 *          session, send authentication requests and verify the responses.
 *
 * @copyright Copyright (c) 2022 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */

#ifndef CORE_SESSION
#define CORE_SESSION

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core.pb.h"
#include "device_authentication_api.h"
#include "ecdsa.h"
#include "wallet.h"

#define SESSION_PUB_KEY_SIZE 33
#define SESSION_PRIV_KEY_SIZE 32
#define SESSION_AGE_SIZE 4

#define SESSION_KEY_INDEX 0

#define SESSION_SERVER_SIGNATURE_SIZE 64

#define SESSION_IV_SIZE 16
#define SESSION_KEY_SIZE 32
#define SESSION_MAC_SIZE 32
/// Bytes an encrypted message adds to its plaintext at most: IV, one block
/// of padding and the MAC
#define SESSION_ENCRYPTION_OVERHEAD                                            \
  (SESSION_IV_SIZE + SESSION_IV_SIZE + SESSION_MAC_SIZE)

extern const uint32_t session_key_rotation[1];

typedef enum {
  SESSION_DEFAULT_ERROR = 0,
  SESSION_MEMORY_ALLOCATION_ERROR,
  SESSION_INPUT_INVALID_ERROR,
  SESSION_KEY_GENERATION_ERROR,
  SESSION_GET_DEVICE_ID_ERROR,
  SESSION_DEVICE_ID_INVALID_ERROR,
  SESSION_SIGNATURE_VERIFICATION_ERROR,
  SESSION_INVALID_STATE_ERROR,    ///< Indicates partial/corrupt session
                                  ///< state
  SESSION_UNKNOWN_ERROR,
  SESSION_ENCRYPTION_ERROR,
  SESSION_DECRYPTION_ERROR,
  SESSION_ENCRYPTION_OK,
  SESSION_DECRYPTION_OK,
  SESSION_OK,
} session_error_type_e;

typedef enum {
  SESSION_INIT = 0,
  SESSION_AWAIT,    ///< Session partial state; device keys generated,
                    ///< await server pub key
  SESSION_LIVE
} session_state_type_e;

#pragma pack(push, 1)
typedef struct {
  uint8_t device_id[DEVICE_SERIAL_SIZE];
  uint8_t random_priv_key[SESSION_PRIV_KEY_SIZE];
  uint8_t random_pub_key[SESSION_PUB_KEY_SIZE];
} session_device_config_t;

typedef struct {
  const core_session_start_begin_request_t *request_pointer;
} session_server_config_t;

typedef struct {
  session_device_config_t device;
  session_server_config_t server;
} session_ctx_t;

typedef struct {
  uint8_t device_id[DEVICE_SERIAL_SIZE];
  uint8_t device_random_priv_key[SESSION_PRIV_KEY_SIZE];
  uint8_t device_random_pub_key[SESSION_PUB_KEY_SIZE];
  uint8_t session_enc_key[SESSION_KEY_SIZE];
  uint8_t session_mac_key[SESSION_KEY_SIZE];
  session_state_type_e state;    ///< Indicates session current state.
} session_private_t;
#pragma pack(pop)

extern session_private_t session;

/**
 * @brief Clears the metadata related to the session configuration.
 *
 * This function zeroes out the memory occupied by the session configuration
 * structure (`session_config_t`). It is typically called when closing or
 * resetting a session.
 */
void core_session_clear_metadata();

/**
 * @brief Parses the start message received from the host.
 *
 * This function processes the session start message and determines the type of
 * request (initiate or start). Depending on the request type, it invokes the
 * corresponding handler functions (`initiate_request()` or `start_request()`).
 *
 * @param core_msg Pointer to the core message containing the session start
 * data.
 */
session_error_type_e core_session_parse_start_message(
    const core_msg_t *core_msg);

/**
 * @brief Encrypts a message for the server, in place.
 *
 * Output: IV (16 random bytes) || AES-256-CBC(PKCS#7 padded data) || MAC,
 * where MAC = HMAC-SHA256(mac key, "X1 session device to server" || IV ||
 * ciphertext). The keys are derived when the session starts.
 *
 * @param InOut_data Plaintext in, encrypted message out
 * @param len Plaintext length in, encrypted length out
 * @param capacity Size of InOut_data; must hold the plaintext plus
 * SESSION_ENCRYPTION_OVERHEAD
 * @return SESSION_ENCRYPTION_OK on success
 */
session_error_type_e session_aes_encrypt(uint8_t *InOut_data,
                                         uint16_t *len,
                                         size_t capacity);

/**
 * @brief Authenticates and decrypts a message from the server, in place.
 *
 * The input is IV || ciphertext || MAC as produced by the server with the
 * label "X1 session server to device". Nothing is decrypted unless the MAC
 * matches, and the padding must be valid PKCS#7.
 *
 * @param InOut_data Encrypted message in, plaintext out
 * @param len Encrypted length in, plaintext length out
 * @return SESSION_DECRYPTION_OK on success
 */
session_error_type_e session_aes_decrypt(uint8_t *InOut_data, uint16_t *len);

#endif    // CORE_SESSION
