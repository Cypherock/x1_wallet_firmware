/**
 * @file    canton_txn.c
 * @author  Cypherock X1 Team
 * @brief   Source file to handle transaction signing logic for CANTON protocol
 *
 * @copyright Copyright (c) 2024 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2024 by HODL TECH PTE LTD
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

#include <pb_decode.h>
#include <stdint.h>
#include <string.h>

#include "canton/canton_topology_txn.pb.h"
#include "canton/sign_topology_txn.pb.h"
#include "canton_api.h"
#include "canton_context.h"
#include "canton_helpers.h"
#include "canton_priv.h"
#include "coin_utils.h"
#include "curves.h"
#include "reconstruct_wallet_flow.h"
#include "status_api.h"
#include "ui_core_confirm.h"
#include "ui_screens.h"
#include "utils.h"
#include "wallet_list.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/
// Serialization versions of the topology txn supported by the device
#define CANTON_TOPOLOGY_TXN_VERSION_30 30
#define CANTON_TOPOLOGY_TXN_VERSION_31 31

// Field tags of the versioned message (com.digitalasset.canton.version.
// UntypedVersionedMessage) that wraps the topology txn
#define CANTON_VERSIONED_MESSAGE_DATA_TAG 1
#define CANTON_VERSIONED_MESSAGE_VERSION_TAG 2

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/
typedef canton_sign_topology_txn_signature_response_t canton_topology_sig_t;

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Checks if the provided query contains expected request.
 * @details The function performs the check on the request type and if the check
 * fails, then it will send an error to the host bitcoin app and return false.
 *
 * @param query Reference to an instance of canton_query_t containing query
 * received from host app
 * @param which_request The expected request type enum
 *
 * @return bool Indicating if the check succeeded or failed
 * @retval true If the query contains the expected request
 * @retval false If the query does not contain the expected request
 */
static bool check_which_request(const canton_query_t *query,
                                pb_size_t which_request);

/**
 * @brief The function prepares and sends empty responses
 *
 * @param which_response Constant value for the response type to be sent
 */
static void send_response(const pb_size_t which_response);

/**
 * @brief Validates the derivation path received in the request from host
 * @details The function validates the provided account derivation path in the
 * request. If invalid path is detected, the function will send an error to the
 * host and return false.
 *
 * @param request Reference to an instance of canton_sign_topology_txn_request_t
 * @return bool Indicating if the verification passed or failed
 * @retval true If all the derivation path entries are valid
 * @retval false If any of the derivation path entries are invalid
 */
static bool validate_request_data(
    const canton_sign_topology_txn_request_t *request);

/**
 * @brief Takes already received and decoded query for the user confirmation.
 * @details The function will verify if the query contains the
 * CANTON_SIGN_topology_TXN_REQUEST_INITIATE_TAG type of request. Additionally,
 * the wallet-id is validated for sanity and the derivation path for the account
 * is also validated. After the validations, user is prompted about the action
 * for confirmation. The function returns true indicating all the validation and
 * user confirmation was a success. The function also duplicates the data from
 * query into the canton_topology_txn_context  for further processing.
 *
 * @param query Constant reference to the decoded query received from the host
 *
 * @return bool Indicating if the function actions succeeded or failed
 * @retval true If all the validation and user confirmation was positive
 * @retval false If any of the validation or user confirmation was negative
 */
static bool handle_initiate_query(const canton_query_t *query);

/**
 * @brief Splits the versioned message into the serialized topology txn and its
 * serialization version.
 * @details Only the canonical form is accepted, i.e. the data field followed by
 * the version field and nothing else.
 *
 * @param message Serialized versioned message
 * @param message_size Size of the serialized versioned message
 * @param txn Set to the start of the topology txn inside the message
 * @param txn_size Set to the size of the topology txn
 * @param version Set to the serialization version of the topology txn
 *
 * @return bool Indicating if the message was split successfully
 */
static bool parse_versioned_message(const uint8_t *message,
                                    uint32_t message_size,
                                    const uint8_t **txn,
                                    uint32_t *txn_size,
                                    uint32_t *version);

/**
 * @brief Decodes a v31 topology txn into the v30 structure.
 * @details The two versions differ only in the PartyToParticipant mapping. The
 * function ensures that the hosting state, which has no v30 counterpart, is
 * active.
 *
 * @param txn Serialized v31 topology txn
 * @param txn_size Size of the serialized topology txn
 * @param proposal Reference to the structure to be populated
 *
 * @return bool Indicating if the txn is valid and was decoded successfully
 */
static bool decode_v31_txn(
    const uint8_t *txn,
    uint32_t txn_size,
    canton_generate_transaction_request_proposal_t *proposal);

/**
 * @brief Checks that a signing key is declared as an ED25519 key serialized as
 * X.509 SubjectPublicKeyInfo, the only type of key the device can hold.
 *
 * @param key Signing key present in the topology txn
 *
 * @return bool Indicating if the declared type of the key is valid
 */
static bool is_ed25519_signing_key(const canton_signing_public_key_t *key);

/**
 * @brief Receives unsigned txn from the host. If reception is successful, it
 * also parses the txn to ensure it's validity.
 * @note In case of any failure, a corresponding message is conveyed to the host
 *
 * @param query Reference to buffer of type canton_query_t
 * @return true If the txn is received in the internal buffers and is valid
 * @return false If the txn could not be received or it's validation failed
 */
static bool fetch_valid_input(canton_query_t *query);

/**
 * @brief Calculates ED25519 curve based signature over the digest of the user
 * verified unsigned txn.
 * @details Seed reconstruction takes place within this function
 *
 * @param signature_buffer Reference to buffer where the signature will be
 * populated
 * @return true If the signature was computed successfully
 * @return false If signature could not be computed - maybe due to some error
 * during seed reconstruction phase
 */
static bool sign_topology_txn(canton_topology_sig_t *sig);

/**
 * @brief Sends signature of the CANTON unsigned txn to the host
 * @details The function waits for the host to send a request of type
 * CANTON_SIGN_topology_TXN_REQUEST_SIGNATURE_TAG and sends the response
 *
 * @param query Reference to buffer of type canton_query_t
 * @param signature Reference to signature to be sent to the host
 * @return true If the signature was sent successfully
 * @return false If the signature could not be sent - maybe due to and P0 event
 * or invalid request received from the host
 */
static bool send_signature(canton_query_t *query,
                           const canton_topology_sig_t *sig);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/
static canton_topology_txn_context_t *canton_topology_txn_context = NULL;

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/
static bool check_which_request(const canton_query_t *query,
                                pb_size_t which_request) {
  if (which_request != query->sign_topology_txn.which_request) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_REQUEST);
    return false;
  }

  return true;
}

static void send_response(const pb_size_t which_response) {
  canton_result_t result =
      init_canton_result(CANTON_RESULT_SIGN_TOPOLOGY_TXN_TAG);
  result.sign_topology_txn.which_response = which_response;
  canton_send_result(&result);
}

static bool validate_request_data(
    const canton_sign_topology_txn_request_t *request) {
  bool status = true;

  if (!canton_derivation_path_guard(request->initiate.derivation_path,
                                    request->initiate.derivation_path_count)) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    status = false;
  }

  return status;
}

static bool handle_initiate_query(const canton_query_t *query) {
  char wallet_name[NAME_SIZE] = "";
  char msg[100] = "";

  // TODO: Handle wallet search failures - eg: Wallet ID not found, Wallet
  // ID found but is invalid/locked wallet
  if (!check_which_request(query,
                           CANTON_SIGN_TOPOLOGY_TXN_REQUEST_INITIATE_TAG) ||
      !validate_request_data(&query->sign_topology_txn) ||
      !get_wallet_name_by_id(query->sign_topology_txn.initiate.wallet_id,
                             (uint8_t *)wallet_name,
                             canton_send_error)) {
    return false;
  }

  snprintf(msg,
           sizeof(msg),
           UI_TEXT_SIGN_TOPOLOGY_TXN_PROMPT,
           CANTON_NAME,
           wallet_name);
  // Take user consent to sign transaction for the wallet
  if (!core_scroll_page(NULL, msg, canton_send_error)) {
    return false;
  }

  set_app_flow_status(CANTON_SIGN_TOPOLOGY_TXN_STATUS_CONFIRM);
  memcpy(&canton_topology_txn_context->init_info,
         &query->sign_topology_txn.initiate,
         sizeof(canton_sign_topology_txn_initiate_request_t));

  send_response(CANTON_SIGN_TOPOLOGY_TXN_RESPONSE_CONFIRMATION_TAG);
  // show processing screen for a minimum duration (additional time will add due
  // to actual processing)
  delay_scr_init(ui_text_processing, DELAY_SHORT);
  return true;
}

static bool parse_versioned_message(const uint8_t *message,
                                    uint32_t message_size,
                                    const uint8_t **txn,
                                    uint32_t *txn_size,
                                    uint32_t *version) {
  pb_istream_t stream = pb_istream_from_buffer(message, message_size);
  pb_wire_type_t wire_type = PB_WT_VARINT;
  uint32_t tag = 0;
  bool eof = false;

  if (!pb_decode_tag(&stream, &wire_type, &tag, &eof) ||
      tag != CANTON_VERSIONED_MESSAGE_DATA_TAG || wire_type != PB_WT_STRING ||
      !pb_decode_varint32(&stream, txn_size) || *txn_size > stream.bytes_left) {
    return false;
  }

  *txn = message + (message_size - stream.bytes_left);

  return pb_read(&stream, NULL, *txn_size) &&
         pb_decode_tag(&stream, &wire_type, &tag, &eof) &&
         tag == CANTON_VERSIONED_MESSAGE_VERSION_TAG &&
         wire_type == PB_WT_VARINT && pb_decode_varint32(&stream, version) &&
         stream.bytes_left == 0;
}

static bool decode_v31_txn(
    const uint8_t *txn,
    uint32_t txn_size,
    canton_generate_transaction_request_proposal_t *proposal) {
  canton_topology_transaction_v31_t txn_v31 =
      CANTON_TOPOLOGY_TRANSACTION_V31_INIT_ZERO;
  // the received bytes are signed, so a field the decoder would skip must be
  // rejected
  if (!canton_check_topology_txn_v31_fields(txn, txn_size) ||
      !decode_canton_serialized_data(txn,
                                     txn_size,
                                     CANTON_TOPOLOGY_TRANSACTION_V31_FIELDS,
                                     &txn_v31,
                                     sizeof(txn_v31))) {
    return false;
  }

  proposal->operation = txn_v31.operation;
  proposal->serial = txn_v31.serial;
  proposal->has_mapping = txn_v31.has_mapping;

  switch (txn_v31.mapping.which_mapping) {
    case CANTON_TOPOLOGY_MAPPING_V31_NAMESPACE_DELEGATION_TAG: {
      proposal->mapping.which_mapping =
          CANTON_TOPOLOGY_MAPPING_NAMESPACE_DELEGATION_TAG;
      proposal->mapping.namespace_delegation =
          txn_v31.mapping.namespace_delegation;
      break;
    }

    case CANTON_TOPOLOGY_MAPPING_V31_PARTY_TO_PARTICIPANT_TAG: {
      const canton_party_to_participant_v31_t *src =
          &txn_v31.mapping.party_to_participant;
      canton_party_to_participant_t *dest =
          &proposal->mapping.party_to_participant;

      if (src->participants_count != 1 ||
          src->participants[0].state !=
              CANTON_PARTY_TO_PARTICIPANT_V31_HOSTING_PARTICIPANT_HOSTING_STATE_ACTIVE) {
        return false;
      }

      proposal->mapping.which_mapping =
          CANTON_TOPOLOGY_MAPPING_PARTY_TO_PARTICIPANT_TAG;
      memzero(dest, sizeof(*dest));
      memcpy(dest->party, src->party, sizeof(dest->party));
      dest->threshold = src->threshold;
      dest->participants_count = src->participants_count;
      memcpy(dest->participants[0].participant_uid,
             src->participants[0].participant_uid,
             sizeof(dest->participants[0].participant_uid));
      dest->participants[0].permission = src->participants[0].permission;
      dest->has_party_signing_keys = src->has_party_signing_keys;
      dest->party_signing_keys = src->party_signing_keys;
      break;
    }

    case CANTON_TOPOLOGY_MAPPING_V31_PARTY_TO_KEY_MAPPING_TAG: {
      proposal->mapping.which_mapping =
          CANTON_TOPOLOGY_MAPPING_PARTY_TO_KEY_MAPPING_TAG;
      proposal->mapping.party_to_key_mapping =
          txn_v31.mapping.party_to_key_mapping;
      break;
    }

    default: {
      return false;
    }
  }

  return true;
}

static bool is_ed25519_signing_key(const canton_signing_public_key_t *key) {
  return key->format ==
             CANTON_CRYPTO_KEY_FORMAT_DER_X509_SUBJECT_PUBLIC_KEY_INFO &&
         key->key_spec == CANTON_SIGNING_KEY_SPEC_EC_CURVE25519;
}

static bool store_party_signing_key(const uint8_t *spki,
                                    const char *party,
                                    canton_unsigned_topology_txn *ut_txn) {
  // DER SubjectPublicKeyInfo: fixed Ed25519 header then the raw key
  const uint8_t *public_key = canton_ed25519_key_from_spki(spki);
  if (NULL == public_key) {
    return false;
  }

  // the party id is derived from the key, so a key that derives the party id
  // is the party's own key
  char party_id[CANTON_PARTY_ID_SIZE] = {0};
  if (!get_party_id(public_key, party_id) || 0 != strcmp(party, party_id)) {
    return false;
  }

  if (ut_txn->has_public_key) {
    return 0 == memcmp(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE);
  }
  memcpy(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE);
  ut_txn->has_public_key = true;
  return true;
}

static bool validate_and_store_party_txn_proposal(
    const canton_generate_transaction_request_proposal_t *proposal,
    canton_unsigned_topology_txn *ut_txn) {
  // topology txns are of type ADD_REPLACE only
  if (proposal->operation != CANTON_TOPOLOGY_CHANGE_OP_ADD_REPLACE) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // a proposal without a mapping would be signed without being validated; a
  // store is not part of a topology transaction
  if (!proposal->has_mapping || proposal->has_store) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  switch (proposal->mapping.which_mapping) {
    case CANTON_TOPOLOGY_MAPPING_NAMESPACE_DELEGATION_TAG: {
      canton_namespace_delegation_t namespace_delegation =
          proposal->mapping.namespace_delegation;
      if (namespace_delegation.which_restriction !=
          CANTON_NAMESPACE_DELEGATION_CAN_SIGN_ALL_MAPPINGS_TAG) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
      if (!namespace_delegation.has_target_key ||
          !is_ed25519_signing_key(&namespace_delegation.target_key)) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // the key is a DER SubjectPublicKeyInfo: a fixed 12-byte Ed25519
      // header followed by the raw key
      uint8_t *public_key = (uint8_t *)canton_ed25519_key_from_spki(
          namespace_delegation.target_key.public_key);
      if (NULL == public_key) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
      if (ut_txn->has_public_key == true) {
        if (memcmp(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE) != 0) {
          canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
          return false;
        }
      } else {
        memcpy(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE);
        ut_txn->has_public_key = true;
      }

      // derive party id from the public key
      char party_id[CANTON_PARTY_ID_SIZE] = {0};
      get_party_id(public_key, party_id);

      if (ut_txn->has_party_id == true) {
        if (strcmp(ut_txn->party_id, party_id) != 0) {
          canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
          return false;
        }
      } else {
        memcpy(ut_txn->party_id, party_id, CANTON_PARTY_ID_SIZE);
        ut_txn->has_party_id = true;
      }

      // compare the namespace(fingerprint) with the namespace in the
      // proposal
      char *namespace_ptr = party_id + CANTON_PARTY_HINT_STR_SIZE +
                            CANTON_PARTY_ID_SEPARATOR_SIZE - 2;
      if (strcmp(namespace_delegation.namespace, namespace_ptr) != 0) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // TODO: validate other fields
      break;
    }

    case CANTON_TOPOLOGY_MAPPING_PARTY_TO_PARTICIPANT_TAG: {
      canton_party_to_participant_t party_to_participant =
          proposal->mapping.party_to_participant;
      if (ut_txn->has_party_id == true) {
        if (strcmp(ut_txn->party_id, party_to_participant.party) != 0) {
          canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
          return false;
        }
      } else {
        memcpy(
            ut_txn->party_id, party_to_participant.party, CANTON_PARTY_ID_SIZE);
        ut_txn->has_party_id = true;
      }

      if (party_to_participant.threshold != 1 ||
          party_to_participant.participants_count != 1) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // a party being onboarded to the participant can not transact yet
      if (party_to_participant.participants[0].permission !=
              CANTON_PARTICIPANT_PERMISSION_CONFIRMATION ||
          party_to_participant.participants[0].has_onboarding) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // the party must be hosted by a known participant, else a host could
      // move it to a participant that sees and confirms its transactions
      if (!canton_is_cypherock_provider_party(
              party_to_participant.participants[0].participant_uid)) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // party signing keys replace the keys of the PartyToKeyMapping for
      // external signing, so they may only be the party's own key
      if (party_to_participant.has_party_signing_keys &&
          (1 != party_to_participant.party_signing_keys.threshold ||
           1 != party_to_participant.party_signing_keys.keys_count ||
           !is_ed25519_signing_key(
               &party_to_participant.party_signing_keys.keys[0]) ||
           !store_party_signing_key(
               party_to_participant.party_signing_keys.keys[0].public_key,
               party_to_participant.party,
               ut_txn))) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
      break;
    }

    case CANTON_TOPOLOGY_MAPPING_PARTY_TO_KEY_MAPPING_TAG: {
      canton_party_to_key_mapping_t party_to_key_mapping =
          proposal->mapping.party_to_key_mapping;
      if (party_to_key_mapping.threshold != 1 ||
          party_to_key_mapping.signing_keys_count != 1 ||
          !is_ed25519_signing_key(&party_to_key_mapping.signing_keys[0])) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      // DER SubjectPublicKeyInfo: fixed Ed25519 header then the raw key
      uint8_t *public_key = (uint8_t *)canton_ed25519_key_from_spki(
          party_to_key_mapping.signing_keys[0].public_key);
      if (NULL == public_key) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }
      if (ut_txn->has_public_key == true) {
        if (memcmp(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE) != 0) {
          canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
          return false;
        }
      } else {
        memcpy(ut_txn->public_key, public_key, CANTON_PUB_KEY_SIZE);
        ut_txn->has_public_key = true;
      }

      // derive party id from the public key
      char party_id[CANTON_PARTY_ID_SIZE] = {0};
      get_party_id(public_key, party_id);

      if (strcmp(party_to_key_mapping.party, party_id) != 0) {
        canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                          ERROR_DATA_FLOW_INVALID_DATA);
        return false;
      }

      if (ut_txn->has_party_id == true) {
        if (strcmp(ut_txn->party_id, party_id) != 0) {
          canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                            ERROR_DATA_FLOW_INVALID_DATA);
          return false;
        }
      } else {
        memcpy(ut_txn->party_id, party_id, CANTON_PARTY_ID_SIZE);
        ut_txn->has_party_id = true;
      }

      break;
    }

    default: {
      canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                        ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }
  }
  return true;
}

static bool parse_and_hash_party_txn_proposal(
    const uint8_t *serialized_txn,
    uint32_t serialized_txn_size,
    canton_unsigned_topology_txn *ut_txn,
    uint8_t *hash) {
  const uint8_t *txn = NULL;
  uint32_t txn_size = 0;
  uint32_t version = 0;
  bool decoded = false;
  canton_generate_transaction_request_proposal_t decoded_proposal =
      CANTON_GENERATE_TRANSACTION_REQUEST_PROPOSAL_INIT_ZERO;

  // decode the proto serialized txn as per its version
  if (parse_versioned_message(
          serialized_txn, serialized_txn_size, &txn, &txn_size, &version)) {
    if (version == CANTON_TOPOLOGY_TXN_VERSION_30) {
      decoded = canton_check_topology_txn_fields(txn, txn_size) &&
                decode_canton_serialized_data(
                    txn,
                    txn_size,
                    CANTON_GENERATE_TRANSACTION_REQUEST_PROPOSAL_FIELDS,
                    &decoded_proposal,
                    sizeof(decoded_proposal));
    } else if (version == CANTON_TOPOLOGY_TXN_VERSION_31) {
      decoded = decode_v31_txn(txn, txn_size, &decoded_proposal);
    }
  }

  if (!decoded) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  // validate the proposal and store only required fields
  if (!validate_and_store_party_txn_proposal(&decoded_proposal, ut_txn)) {
    return false;
  }

  // hash the serialized txn and store the hash in the
  // canton_topology_txn_context
  memzero(hash, CANTON_HASH_PREFIX_SIZE + SHA256_DIGEST_LENGTH);
  sha256_canton(CANTON_TOPOLOGY_TXN_HASH_PURPOSE,
                serialized_txn,
                serialized_txn_size,
                hash);

  return true;
}

static bool fetch_valid_input(canton_query_t *query) {
  canton_unsigned_topology_txn *ut_txn =
      &canton_topology_txn_context->unsigned_topology_txn;
  ut_txn->has_party_id = false;
  ut_txn->has_public_key = false;

  uint32_t topology_txns_count =
      canton_topology_txn_context->init_info.topology_txns_count;
  if (topology_txns_count < 1 ||
      topology_txns_count > CANTON_MAX_TOPOLOGY_TXNS_COUNT) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }
  // receives all topology_txns_count number of topology txns one by one
  for (int i = 0; i < topology_txns_count; i++) {
    if (!canton_get_query(query, CANTON_QUERY_SIGN_TOPOLOGY_TXN_TAG) ||
        !check_which_request(query,
                             CANTON_SIGN_TOPOLOGY_TXN_REQUEST_TXN_DATA_TAG)) {
      return false;
    }

    if (!parse_and_hash_party_txn_proposal(
            query->sign_topology_txn.txn_data.serialized_txn.bytes,
            query->sign_topology_txn.txn_data.serialized_txn.size,
            ut_txn,
            ut_txn->party_txns[i].hash)) {
      return false;
    }

    // send the response
    send_response(CANTON_SIGN_TOPOLOGY_TXN_RESPONSE_DATA_ACCEPTED_TAG);
  }

  return true;
}

static bool sign_topology_txn(canton_topology_sig_t *sig) {
  uint8_t seed[64] = {0};
  if (!reconstruct_seed(canton_topology_txn_context->init_info.wallet_id,
                        seed,
                        canton_send_error)) {
    memzero(seed, sizeof(seed));
    // TODO: handle errors of reconstruction flow
    return false;
  }

  set_app_flow_status(CANTON_SIGN_TOPOLOGY_TXN_STATUS_SEED_GENERATED);

  uint8_t digest[CANTON_HASH_PREFIX_SIZE + SHA256_DIGEST_LENGTH] = {0};
  hash_party_txns(canton_topology_txn_context->unsigned_topology_txn.party_txns,
                  canton_topology_txn_context->init_info.topology_txns_count,
                  digest);

  HDNode hdnode = {0};
  if (!derive_hdnode_from_path(
          canton_topology_txn_context->init_info.derivation_path,
          canton_topology_txn_context->init_info.derivation_path_count,
          ED25519_NAME,
          seed,
          &hdnode)) {
    canton_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    memzero(&hdnode, sizeof(hdnode));
    memzero(digest, sizeof(digest));
    memzero(seed, sizeof(seed));
    return false;
  }

  // match public key with the public key in the proposal
  if (!canton_topology_txn_context->unsigned_topology_txn.has_party_id ||
      !verify_party_id(
          hdnode.public_key + 1,
          canton_topology_txn_context->unsigned_topology_txn.party_id)) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    memzero(&hdnode, sizeof(hdnode));
    memzero(digest, sizeof(digest));
    memzero(seed, sizeof(seed));
    return false;
  }

  // the signature is verified before release (Ed25519 is deterministic)
  bool status = ed25519_sign_checked(digest,
                                     CANTON_HASH_SIZE,
                                     hdnode.private_key,
                                     hdnode.public_key + 1,
                                     sig->signature);

  memzero(digest, sizeof(digest));
  memzero(seed, sizeof(seed));
  memzero(&hdnode, sizeof(hdnode));

  if (!status) {
    canton_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
  }
  return status;
}

static bool send_signature(canton_query_t *query,
                           const canton_topology_sig_t *sig) {
  canton_result_t result =
      init_canton_result(CANTON_RESULT_SIGN_TOPOLOGY_TXN_TAG);
  result.sign_topology_txn.which_response =
      CANTON_SIGN_TOPOLOGY_TXN_RESPONSE_SIGNATURE_TAG;

  if (!canton_get_query(query, CANTON_QUERY_SIGN_TOPOLOGY_TXN_TAG) ||
      !check_which_request(query,
                           CANTON_SIGN_TOPOLOGY_TXN_REQUEST_SIGNATURE_TAG)) {
    return false;
  }

  memcpy(
      &result.sign_topology_txn.signature, sig, sizeof(canton_topology_sig_t));

  canton_send_result(&result);
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void canton_sign_topology_transaction(canton_query_t *query) {
  canton_topology_txn_context = (canton_topology_txn_context_t *)malloc(
      sizeof(canton_topology_txn_context_t));
  if (NULL == canton_topology_txn_context) {
    canton_send_error(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    return;
  }
  memzero(canton_topology_txn_context, sizeof(canton_topology_txn_context_t));

  canton_topology_sig_t sig = {0};

  if (handle_initiate_query(query) && fetch_valid_input(query) &&
      sign_topology_txn(&sig) && send_signature(query, &sig)) {
    delay_scr_init(ui_text_check_cysync, DELAY_TIME);
  }

  if (canton_topology_txn_context) {
    free(canton_topology_txn_context);
    canton_topology_txn_context = NULL;
  }

  return;
}
