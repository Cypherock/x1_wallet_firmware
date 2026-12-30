/**
 * @file    canton_txn_encoding.c
 * @author  Cypherock X1 Team
 * @brief   Utilities specific to Canton chains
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

#include "canton_txn_encoding.h"

#include <errno.h>
#include <sha2.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "canton/canton_prepared_transaction.pb.h"
#include "canton/canton_txn_nodes.pb.h"
#include "canton/canton_value.pb.h"
#include "canton/sign_txn.pb.h"
#include "canton_api.h"
#include "canton_context.h"
#include "canton_helpers.h"
#include "canton_priv.h"
#include "pb_decode.h"
#include "utils.h"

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

/**
 * @brief Finds node seed with the given node id
 * @param node_id[in] Node id of the seed to find
 *
 * @returns Returns node seed if found otherwise null
 */
static inline const canton_node_seed_t *get_node_seed_from_node_id(
    int32_t node_id);

/**
 * @brief Finds hashed encoded node with the given node id
 * @param node_id[in] Node id of the node to find
 *
 * @returns Returns @ref canton_txn_node_hash_t instance if found otherwise null
 */
static inline const canton_txn_node_hash_t *get_hashed_encoded_node_from_id(
    int32_t node_id);

/**
 * @brief Encodes int32 protobuf type
 * @param value[in] int32 value
 * @param buf[out] Out buffer
 */
static inline void encode_int32(int32_t value, uint8_t *buf);

/**
 * @brief Encodes int64 protobuf type
 * @param value[in] int64 value
 * @param buf[out] Out buffer
 */
static inline void encode_int64(int64_t value, uint8_t *buf);

/**
 * @brief Returns the string, or "" for an absent one
 * @details Host-supplied strings are decoded as FT_POINTER fields, so an
 * absent field is NULL. Proto3 treats an absent string as empty, so it is
 * sized, encoded and compared as "".
 */
static const char *cstr(const char *str) {
  return (NULL == str) ? "" : str;
}

/*
 * The hash_* functions below encode their input and feed the encoding straight
 * to the given SHA-256 context. The encoding of a node can be as large as the
 * node itself, so it is never held in memory.
 */

/// Hashes a single byte
static void hash_byte(SHA256_CTX *ctx, uint8_t value);

/// Hashes an int32 as 4 big endian bytes
static void hash_int32(SHA256_CTX *ctx, int32_t value);

/// Hashes an int64 as 8 big endian bytes
static void hash_int64(SHA256_CTX *ctx, int64_t value);

/// Hashes a string, prefixed with its length
static void hash_string(SHA256_CTX *ctx, const char *str);

/// Hashes the count of strings and then each string
static void hash_strings(SHA256_CTX *ctx, char **strs, size_t count);

/// Hashes the bytes represented by a hex string, prefixed with their count.
/// Only whole hex pairs are considered
static void hash_hex_string(SHA256_CTX *ctx, const char *str);

/**
 * @brief Hashes a dotted name (e.g. a module name) as a count and its non-empty
 * parts, each as a length-prefixed string. Empty parts are skipped.
 */
static void hash_dotted_name(SHA256_CTX *ctx, const char *name);

/// Hashes an identifier @ref canton_identifier_t
static void hash_identifier(SHA256_CTX *ctx, const canton_identifier_t *ident);

/// Hashes an identifier preceded by a flag telling if it is present
static void hash_optional_identifier(SHA256_CTX *ctx,
                                     bool present,
                                     const canton_identifier_t *ident);

/**
 * @brief Hashes a value @ref canton_value_t
 * @details An absent value, or one of an unknown type, has no encoding. It is
 * rejected: skipping it would let two different transactions have the same
 * hash, so that one could be displayed and the other one signed.
 *
 * @return bool Indicating if the value and all the values in it are valid
 */
static bool hash_value(SHA256_CTX *ctx, const canton_value_t *value);

/**
 * @brief Hashes the count of the children and then the hash of each child
 *
 * @param ctx SHA-256 context
 * @param children Node ids of the children
 * @param count Number of children
 *
 * @return bool false if any child is not hashed yet or already has a parent
 */
static bool hash_children(SHA256_CTX *ctx, char **children, size_t count);

/**
 * @brief Hashes the fetch node @ref canton_fetch_t
 */
static void hash_fetch_node(SHA256_CTX *ctx, const canton_fetch_t *node);

/**
 * @brief Hashes the exercise node @ref canton_exercise_t and collects the
 * details to be displayed from it
 *
 * @param ctx SHA-256 context
 * @param node Reference to @ref canton_exercise_t instance
 * @param node_id Id of the given node
 *
 * @return bool Indicating if the node is valid
 */
static bool hash_exercise_node(SHA256_CTX *ctx,
                               const canton_exercise_t *node,
                               int32_t node_id);

/**
 * @brief Hashes the create node @ref canton_create_t and collects the details
 * to be displayed from it
 *
 * @param ctx SHA-256 context
 * @param node Reference to @ref canton_create_t instance
 * @param node_id Id of the given node
 *
 * @return bool Indicating if the node is valid
 */
static bool hash_create_node(SHA256_CTX *ctx,
                             const canton_create_t *node,
                             int32_t node_id);

/**
 * @brief Hashes the rollback node @ref canton_rollback_t
 *
 * @return bool Indicating if the node is valid
 */
static bool hash_rollback_node(SHA256_CTX *ctx, const canton_rollback_t *node);

/**
 * @brief Hashes a node of any of the supported types
 *
 * @param ctx SHA-256 context
 * @param node Reference to @ref canton_daml_transaction_d_node_t instance
 * @param node_id Id of the given node
 *
 * @return bool Indicating if the node is valid
 */
static bool hash_node(SHA256_CTX *ctx,
                      const canton_daml_transaction_d_node_t *node,
                      int32_t node_id);

/**
 * @brief Hashes the metadata @ref canton_sign_txn_canton_metadata_t
 */
static void hash_metadata(SHA256_CTX *ctx,
                          const canton_sign_txn_canton_metadata_t *metadata);

/**
 * @brief Parses and stores transaction fields which are to be displayed for
 * user verification For now it parses & stores Amount, Receiver address.
 *
 * @param value[in] Reference to @ref canton_value_t instance
 */
static bool parse_display_info(const char *choice_id,
                               const canton_value_t *chosen_value,
                               bool input_contract,
                               bool create_node,
                               bool *recognized);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

const static uint32_t PREPARED_TRANSACTION_HASH_PURPOSE = 0x30000000;
/// node id used when encoding metadata input contracts (not part of the tree)
#define INPUT_CONTRACT_NODE_ID (-10)
const static uint8_t HASHING_SCHEME_VERSION_V2 = 0x02;
const static uint8_t NODE_ENCODING_VERSION = 0x01;
const static uint8_t CREATE_NODE_TAG = 0x00;
const static uint8_t EXERCISE_NODE_TAG = 0x01;
const static uint8_t FETCH_NODE_TAG = 0x02;
const static uint8_t ROLLBACK_NODE_TAG = 0x03;

const static char *TRANSFER_CHOICE_ID = "TransferFactory_Transfer";
const static char *TAP_CHOICE_ID = "AmuletRules_DevNet_Tap";
const static char *WITHDRAW_CHOICE_ID = "TransferInstruction_Withdraw";
const static char *ACCEPT_CHOICE_ID = "TransferInstruction_Accept";
const static char *REJECT_CHOICE_ID = "TransferInstruction_Reject";
const static char *PREAPPROVAL_CHOICE_ID = "TransferPreapprovalProposal";
const static char *MERGE_DELEGATION_PROPOSAL_CHOICE_ID =
    "MergeDelegationProposal";
const static char *MERGE_DELEGATION_CHOICE_ID = "MergeDelegation";
const static char *CANTON_TRANSFER_INSTRUCTION = "AmuletTransferInstruction";
const static char *CANTON_TRANSFER_OFFER =
    "TransferOffer";    // Tokens use TransferOffer; atleast CBTC uses this;
                        // Verify when supporting other tokens
// Cantor8 token registry (eg. aSOL) uses Cantor8.Token.Transfer:
// TransferInstruction; its `transfer` field is the standard Splice Transfer
const static char *CANTON_TOKEN_TRANSFER_INSTRUCTION = "TransferInstruction";
const static char *TRANSFER_LABEL = "transfer";
const static char *SENDER_LABEL = "sender";
const static char *RECEIVER_LABEL = "receiver";
const static char *AMOUNT_LABEL = "amount";
const static char *START_TIME_LABEL = "requestedAt";
const static char *EXPIRY_TIME_LABEL = "executeBefore";
const static char *INSTRUMENT_ID_LABEL = "instrumentId";
const static char *ADMIN_LABEL = "admin";
const static char *ID_LABEL = "id";
const static char *DELEGATION_LABEL = "delegation";
const static char *OWNER_LABEL = "owner";
const static char *PROVIDER_LABEL = "provider";
const static char *OPERATOR_LABEL = "operator";
const static char *META_LABEL = "meta";
const static char *VALUES_LABEL = "values";
// key of the transfer memo in the token standard metadata
const static char *MEMO_KEY = "splice.lfdecentralizedtrust.org/reason";

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static inline const canton_node_seed_t *get_node_seed_from_node_id(
    int32_t node_id) {
  const canton_node_seed_t *node_seeds =
      canton_txn_context->unsigned_txn.txn_node_seeds;

  for (size_t i = 0;
       i < canton_txn_context->unsigned_txn.txn_meta.node_seeds_count;
       i++) {
    if (node_id == node_seeds[i].node_id) {
      return &node_seeds[i];
    }
  }
  return NULL;
}

/// node ids are decimal strings; anything else must not alias node 0
static bool parse_node_id(const char *str, int32_t *node_id) {
  if (NULL == str || '\0' == *str) {
    return false;
  }
  char *end = NULL;
  long value = strtol(str, &end, 10);
  if ('\0' != *end || value < 0 || value > INT32_MAX) {
    return false;
  }
  *node_id = (int32_t)value;
  return true;
}

static inline const canton_txn_node_hash_t *get_hashed_encoded_node_from_id(
    int32_t node_id) {
  const canton_txn_node_hash_t *node_hashes =
      canton_txn_context->unsigned_txn.txn_node_hashes;

  // only entries already parsed and hashed by the device
  for (size_t i = 0; i < canton_txn_context->unsigned_txn.txn_node_hashes_count;
       i++) {
    if (node_id == node_hashes[i].node_id) {
      return &node_hashes[i];
    }
  }
  return NULL;
}

/**
 * Looks up an already hashed node and marks it as used. Every node must be
 * used exactly once (as a child or as a root) so the signed tree is exactly
 * the set of nodes that were parsed.
 */
static const canton_txn_node_hash_t *reference_hashed_node(int32_t node_id) {
  canton_txn_node_hash_t *node_hashes =
      canton_txn_context->unsigned_txn.txn_node_hashes;

  for (size_t i = 0; i < canton_txn_context->unsigned_txn.txn_node_hashes_count;
       i++) {
    if (node_id == node_hashes[i].node_id) {
      if (node_hashes[i].referenced) {
        return NULL;
      }
      node_hashes[i].referenced = true;
      return &node_hashes[i];
    }
  }
  return NULL;
}

static bool is_root_node(int32_t node_id) {
  const canton_sign_txn_transaction_metadata_t *meta =
      &canton_txn_context->unsigned_txn.txn_meta;
  for (size_t i = 0; i < meta->roots_count; i++) {
    int32_t root_id = 0;
    if (parse_node_id(meta->roots[i], &root_id) && node_id == root_id) {
      return true;
    }
  }
  return false;
}

/**
 * Display info comes only from root nodes (the action the user signs) and from
 * input contracts (the details of the instruction a root acts on). Child
 * nodes are consequences of the root and are not shown. At most one
 * recognized action is accepted from each.
 */
static bool collect_display_info(int32_t node_id,
                                 bool create_node,
                                 const char *choice_id,
                                 const canton_value_t *value,
                                 const char *contract_id) {
  canton_unsigned_txn *ut_txn = &canton_txn_context->unsigned_txn;
  bool input_contract = (INPUT_CONTRACT_NODE_ID == node_id);
  if (!input_contract && !is_root_node(node_id)) {
    return true;
  }

  bool recognized = false;
  if (!parse_display_info(
          choice_id, value, input_contract, create_node, &recognized)) {
    return false;
  }
  if (!recognized) {
    return true;
  }

  uint8_t *count = input_contract ? &ut_txn->input_contract_action_count
                                  : &ut_txn->root_action_count;
  char *action_contract_id = input_contract
                                 ? ut_txn->input_contract_action_contract_id
                                 : ut_txn->root_action_contract_id;
  if (0 != *count || NULL == contract_id ||
      strnlen(contract_id, CANTON_CONTRACT_ID_STR_SIZE_MAX) >=
          CANTON_CONTRACT_ID_STR_SIZE_MAX) {
    return false;
  }
  (*count)++;
  strcpy(action_contract_id, contract_id);
  return true;
}

static inline void encode_int32(int32_t value, uint8_t *buf) {
  buf[0] = (value >> 24) & 0xFF;
  buf[1] = (value >> 16) & 0xFF;
  buf[2] = (value >> 8) & 0xFF;
  buf[3] = value & 0xFF;
}

static inline void encode_int64(int64_t value, uint8_t *buf) {
  for (int i = 0; i < 8; ++i) {
    buf[7 - i] = (value >> (i * 8)) & 0xFF;
  }
}

static void hash_byte(SHA256_CTX *ctx, uint8_t value) {
  sha256_Update(ctx, &value, sizeof(value));
}

static void hash_int32(SHA256_CTX *ctx, int32_t value) {
  uint8_t buf[4] = {0};
  encode_int32(value, buf);
  sha256_Update(ctx, buf, sizeof(buf));
}

static void hash_int64(SHA256_CTX *ctx, int64_t value) {
  uint8_t buf[8] = {0};
  encode_int64(value, buf);
  sha256_Update(ctx, buf, sizeof(buf));
}

static void hash_string(SHA256_CTX *ctx, const char *str) {
  // TODO: Reject the strings that are not valid utf8
  str = cstr(str);
  size_t len = strlen(str);
  hash_int32(ctx, (int32_t)len);
  sha256_Update(ctx, (const uint8_t *)str, len);
}

static void hash_strings(SHA256_CTX *ctx, char **strs, size_t count) {
  hash_int32(ctx, (int32_t)count);
  for (size_t i = 0; i < count; i++) {
    hash_string(ctx, strs[i]);
  }
}

static void hash_hex_string(SHA256_CTX *ctx, const char *str) {
  str = cstr(str);
  size_t remaining = strlen(str) / 2;
  hash_int32(ctx, (int32_t)remaining);

  uint8_t bytes[32] = {0};
  while (0 < remaining) {
    size_t count = (remaining < sizeof(bytes)) ? remaining : sizeof(bytes);
    hex_string_to_byte_array(str, count * 2, bytes);
    sha256_Update(ctx, bytes, count);
    str += count * 2;
    remaining -= count;
  }
}

static void hash_dotted_name(SHA256_CTX *ctx, const char *name) {
  name = cstr(name);

  int32_t count = 0;
  for (const char *part = name; '\0' != *part;) {
    size_t len = strcspn(part, ".");
    if (0 < len) {
      count++;
    }
    part += len + ('.' == part[len] ? 1 : 0);
  }
  hash_int32(ctx, count);

  for (const char *part = name; '\0' != *part;) {
    size_t len = strcspn(part, ".");
    if (0 < len) {
      hash_int32(ctx, (int32_t)len);
      sha256_Update(ctx, (const uint8_t *)part, len);
    }
    part += len + ('.' == part[len] ? 1 : 0);
  }
}

static void hash_identifier(SHA256_CTX *ctx, const canton_identifier_t *ident) {
  hash_string(ctx, ident->package_id);
  hash_dotted_name(ctx, ident->module_name);
  hash_dotted_name(ctx, ident->entity_name);
}

static void hash_optional_identifier(SHA256_CTX *ctx,
                                     bool present,
                                     const canton_identifier_t *ident) {
  hash_byte(ctx, present ? 0x01 : 0x00);
  if (present) {
    hash_identifier(ctx, ident);
  }
}

static bool hash_value(SHA256_CTX *ctx, const canton_value_t *value) {
  if (NULL == value) {
    return false;
  }

  switch (value->which_sum) {
    case CANTON_VALUE_UNIT_TAG: {
      hash_byte(ctx, 0x00);
      break;
    }
    case CANTON_VALUE_BOOLEAN_TAG: {
      hash_byte(ctx, 0x01);
      hash_byte(ctx, value->boolean ? 0x01 : 0x00);
      break;
    }
    case CANTON_VALUE_INT64_TAG: {
      hash_byte(ctx, 0x02);
      hash_int64(ctx, value->int64);
      break;
    }
    case CANTON_VALUE_NUMERIC_TAG: {
      hash_byte(ctx, 0x03);
      hash_string(ctx, value->numeric);
      break;
    }
    case CANTON_VALUE_TIMESTAMP_TAG: {
      hash_byte(ctx, 0x04);
      hash_int64(ctx, value->timestamp);
      break;
    }
    case CANTON_VALUE_DATE_TAG: {
      hash_byte(ctx, 0x05);
      hash_int32(ctx, value->date);
      break;
    }
    case CANTON_VALUE_PARTY_TAG: {
      hash_byte(ctx, 0x06);
      hash_string(ctx, value->party);
      break;
    }
    case CANTON_VALUE_TEXT_TAG: {
      hash_byte(ctx, 0x07);
      hash_string(ctx, value->text);
      break;
    }
    case CANTON_VALUE_CONTRACT_ID_TAG: {
      hash_byte(ctx, 0x08);
      hash_hex_string(ctx, value->contract_id);
      break;
    }
    case CANTON_VALUE_OPTIONAL_TAG: {
      hash_byte(ctx, 0x09);
      bool present = (NULL != value->optional->value);
      hash_byte(ctx, present ? 0x01 : 0x00);
      if (present && !hash_value(ctx, value->optional->value)) {
        return false;
      }
      break;
    }
    case CANTON_VALUE_LIST_TAG: {
      hash_byte(ctx, 0x0a);
      hash_int32(ctx, value->list->elements_count);
      for (size_t i = 0; i < value->list->elements_count; i++) {
        if (!hash_value(ctx, &value->list->elements[i])) {
          return false;
        }
      }
      break;
    }
    case CANTON_VALUE_TEXT_MAP_TAG: {
      hash_byte(ctx, 0x0b);
      hash_int32(ctx, value->text_map->entries_count);
      for (size_t i = 0; i < value->text_map->entries_count; i++) {
        hash_string(ctx, value->text_map->entries[i].key);
        if (!hash_value(ctx, value->text_map->entries[i].value)) {
          return false;
        }
      }
      break;
    }
    case CANTON_VALUE_RECORD_TAG: {
      hash_byte(ctx, 0x0c);
      hash_optional_identifier(
          ctx, value->record->has_record_id, &value->record->record_id);
      hash_int32(ctx, value->record->fields_count);
      for (size_t i = 0; i < value->record->fields_count; i++) {
        const canton_record_field_t *field = &value->record->fields[i];

        // optional label
        bool has_label = ('\0' != *cstr(field->label));
        hash_byte(ctx, has_label ? 0x01 : 0x00);
        if (has_label) {
          hash_string(ctx, field->label);
        }
        if (!hash_value(ctx, field->value)) {
          return false;
        }
      }
      break;
    }
    case CANTON_VALUE_VARIANT_TAG: {
      hash_byte(ctx, 0x0d);
      hash_optional_identifier(
          ctx, value->variant->has_variant_id, &value->variant->variant_id);
      hash_string(ctx, value->variant->constructor);
      if (!hash_value(ctx, value->variant->value)) {
        return false;
      }
      break;
    }
    case CANTON_VALUE_ENUM_T_TAG: {
      hash_byte(ctx, 0x0e);
      hash_optional_identifier(
          ctx, value->enum_t.has_enum_id, &value->enum_t.enum_id);
      hash_string(ctx, value->enum_t.constructor);
      break;
    }
    case CANTON_VALUE_GEN_MAP_TAG: {
      hash_byte(ctx, 0x0f);
      hash_int32(ctx, value->gen_map->entries_count);
      for (size_t i = 0; i < value->gen_map->entries_count; i++) {
        if (!hash_value(ctx, value->gen_map->entries[i].key)) {
          return false;
        }
        if (!hash_value(ctx, value->gen_map->entries[i].value)) {
          return false;
        }
      }
      break;
    }
    default: {
      return false;
    }
  }
  return true;
}

static bool hash_children(SHA256_CTX *ctx, char **children, size_t count) {
  hash_int32(ctx, (int32_t)count);
  for (size_t i = 0; i < count; i++) {
    int32_t node_id = 0;
    const canton_txn_node_hash_t *child_hash =
        parse_node_id(children[i], &node_id) ? reference_hashed_node(node_id)
                                             : NULL;
    if (NULL == child_hash) {
      return false;
    }
    sha256_Update(ctx, child_hash->hash, SHA256_DIGEST_LENGTH);
  }
  return true;
}

static void hash_fetch_node(SHA256_CTX *ctx, const canton_fetch_t *node) {
  hash_byte(ctx, NODE_ENCODING_VERSION);
  hash_string(ctx, node->lf_version);
  hash_byte(ctx, FETCH_NODE_TAG);
  hash_hex_string(ctx, node->contract_id);
  hash_string(ctx, node->package_name);
  hash_identifier(ctx, &node->template_id);
  hash_strings(ctx, node->signatories, node->signatories_count);
  hash_strings(ctx, node->stakeholders, node->stakeholders_count);
  hash_optional_identifier(ctx, node->has_interface_id, &node->interface_id);
  hash_strings(ctx, node->acting_parties, node->acting_parties_count);
}

static bool hash_exercise_node(SHA256_CTX *ctx,
                               const canton_exercise_t *node,
                               int32_t node_id) {
  // an exercise node must have a seed
  const canton_node_seed_t *seed = get_node_seed_from_node_id(node_id);
  if (NULL == seed) {
    return false;
  }

  // amount, receiver address etc. are stored in the chosen value
  if (!collect_display_info(node_id,
                            false,
                            node->choice_id,
                            node->chosen_value,
                            node->contract_id)) {
    return false;
  }

  hash_byte(ctx, NODE_ENCODING_VERSION);
  hash_string(ctx, node->lf_version);
  hash_byte(ctx, EXERCISE_NODE_TAG);
  sha256_Update(ctx, seed->seed.bytes, seed->seed.size);
  hash_hex_string(ctx, node->contract_id);
  hash_string(ctx, node->package_name);
  hash_identifier(ctx, &node->template_id);
  hash_strings(ctx, node->signatories, node->signatories_count);
  hash_strings(ctx, node->stakeholders, node->stakeholders_count);
  hash_strings(ctx, node->acting_parties, node->acting_parties_count);
  hash_optional_identifier(ctx, node->has_interface_id, &node->interface_id);
  hash_string(ctx, node->choice_id);
  if (!hash_value(ctx, node->chosen_value)) {
    return false;
  }
  hash_byte(ctx, node->consuming ? 0x01 : 0x00);

  // optional exercise result
  bool has_result = (NULL != node->exercise_result);
  hash_byte(ctx, has_result ? 0x01 : 0x00);
  if (has_result && !hash_value(ctx, node->exercise_result)) {
    return false;
  }

  hash_strings(ctx, node->choice_observers, node->choice_observers_count);
  return hash_children(ctx, node->children, node->children_count);
}

static bool hash_create_node(SHA256_CTX *ctx,
                             const canton_create_t *node,
                             int32_t node_id) {
  if (!node->has_template_id ||
      !collect_display_info(node_id,
                            true,
                            node->template_id.entity_name,
                            node->argument,
                            node->contract_id)) {
    return false;
  }

  hash_byte(ctx, NODE_ENCODING_VERSION);
  hash_string(ctx, node->lf_version);
  hash_byte(ctx, CREATE_NODE_TAG);

  // optional node seed
  const canton_node_seed_t *seed = get_node_seed_from_node_id(node_id);
  hash_byte(ctx, (NULL != seed) ? 0x01 : 0x00);
  if (NULL != seed) {
    sha256_Update(ctx, seed->seed.bytes, seed->seed.size);
  }

  hash_hex_string(ctx, node->contract_id);
  hash_string(ctx, node->package_name);
  hash_identifier(ctx, &node->template_id);
  if (!hash_value(ctx, node->argument)) {
    return false;
  }
  hash_strings(ctx, node->signatories, node->signatories_count);
  hash_strings(ctx, node->stakeholders, node->stakeholders_count);
  return true;
}

static bool hash_rollback_node(SHA256_CTX *ctx, const canton_rollback_t *node) {
  hash_byte(ctx, NODE_ENCODING_VERSION);
  hash_byte(ctx, ROLLBACK_NODE_TAG);
  return hash_children(ctx, node->children, node->children_count);
}

static bool hash_node(SHA256_CTX *ctx,
                      const canton_daml_transaction_d_node_t *node,
                      int32_t node_id) {
  if (CANTON_DAML_TRANSACTION_D_NODE_V1_TAG != node->which_versioned_node) {
    return false;
  }

  switch (node->v1.which_node_type) {
    case CANTON_NODE_CREATE_TAG: {
      return hash_create_node(ctx, &node->v1.create, node_id);
    }
    case CANTON_NODE_FETCH_TAG: {
      hash_fetch_node(ctx, &node->v1.fetch);
      return true;
    }
    case CANTON_NODE_EXERCISE_TAG: {
      return hash_exercise_node(ctx, &node->v1.exercise, node_id);
    }
    case CANTON_NODE_ROLLBACK_TAG: {
      return hash_rollback_node(ctx, &node->v1.rollback);
    }
    default: {
      return false;
    }
  }
}

static void hash_metadata(SHA256_CTX *ctx,
                          const canton_sign_txn_canton_metadata_t *metadata) {
  hash_byte(ctx, 0x01);

  hash_int32(ctx, metadata->submitter_info.act_as_count);
  for (size_t i = 0; i < metadata->submitter_info.act_as_count; i++) {
    hash_string(ctx, metadata->submitter_info.act_as[i]);
  }

  hash_string(ctx, metadata->submitter_info.command_id);
  hash_string(ctx, metadata->transaction_uuid);
  hash_int32(ctx, metadata->mediator_group);
  hash_string(ctx, metadata->synchronizer_id);

  hash_byte(ctx, metadata->has_min_ledger_effective_time ? 0x01 : 0x00);
  if (metadata->has_min_ledger_effective_time) {
    hash_int64(ctx, metadata->min_ledger_effective_time);
  }

  hash_byte(ctx, metadata->has_max_ledger_effective_time ? 0x01 : 0x00);
  if (metadata->has_max_ledger_effective_time) {
    hash_int64(ctx, metadata->max_ledger_effective_time);
  }

  hash_int64(ctx, metadata->preparation_time);
}

static bool copy_display_string(char *dst, size_t dst_size, const char *src) {
  // displayed strings (party ids, amounts, instrument ids) are host supplied
  // (FT_POINTER) with no decode-time bound; a string that does not fit is
  // rejected rather than truncated
  if (NULL == src) {
    return false;
  }
  size_t len = strnlen(src, dst_size);
  if (len >= dst_size) {
    return false;
  }
  memcpy(dst, src, len + 1);
  return true;
}

/// fields read for display, tracked per record by claim_display_field
enum {
  DISPLAY_FIELD_TRANSFER = 1 << 0,
  DISPLAY_FIELD_SENDER = 1 << 1,
  DISPLAY_FIELD_RECEIVER = 1 << 2,
  DISPLAY_FIELD_AMOUNT = 1 << 3,
  DISPLAY_FIELD_START_TIME = 1 << 4,
  DISPLAY_FIELD_EXPIRY_TIME = 1 << 5,
  DISPLAY_FIELD_INSTRUMENT_ID = 1 << 6,
  DISPLAY_FIELD_META = 1 << 7,
  DISPLAY_FIELD_ID = 1 << 8,
  DISPLAY_FIELD_ADMIN = 1 << 9,
  DISPLAY_FIELD_PROVIDER = 1 << 10,
  DISPLAY_FIELD_DELEGATION = 1 << 11,
  DISPLAY_FIELD_OWNER = 1 << 12,
  DISPLAY_FIELD_OPERATOR = 1 << 13,
};

/**
 * A field read for display may appear only once in its record, and only with
 * its expected type: a second copy would replace the value shown, and a copy
 * of another type would be signed without being shown.
 */
static bool claim_display_field(const canton_value_t *value,
                                pb_size_t expected_tag,
                                uint16_t *seen,
                                uint16_t field) {
  if (expected_tag != value->which_sum || 0 != (*seen & field)) {
    return false;
  }
  *seen |= field;
  return true;
}

/**
 * Formats the memo for display: in full up to CANTON_MEMO_DISPLAY_FULL_MAX
 * chars, else its first CANTON_MEMO_DISPLAY_PREFIX chars and the count of the
 * hidden ones, so an appended tail still changes what is shown. Chars that
 * are not printable ASCII are shown as '?'.
 */
static void set_memo_display(canton_txn_display_info_t *display_info,
                             const char *memo) {
  size_t len = strlen(memo);
  size_t shown =
      (len <= CANTON_MEMO_DISPLAY_FULL_MAX) ? len : CANTON_MEMO_DISPLAY_PREFIX;

  memzero(display_info->memo_display, sizeof(display_info->memo_display));
  for (size_t i = 0; i < shown; i++) {
    unsigned char c = (unsigned char)memo[i];
    display_info->memo_display[i] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
  }
  if (shown < len) {
    snprintf(display_info->memo_display + shown,
             sizeof(display_info->memo_display) - shown,
             "... (+%lu chars)",
             (unsigned long)(len - shown));
  }
  display_info->has_memo = (0 < len);
}

/**
 * Reads the memo from the transfer metadata record (meta.values[MEMO_KEY]).
 * A memo key given twice is rejected, as only one of the values could be shown.
 */
static bool parse_memo_from_meta_record(
    const canton_record_t *meta_record,
    canton_txn_display_info_t *display_info) {
  bool memo_seen = false;
  for (size_t i = 0; i < meta_record->fields_count; i++) {
    const canton_record_field_t *meta_field = &meta_record->fields[i];
    const canton_value_t *meta_value = meta_field->value;
    if (!meta_value || 0 != strcmp(cstr(meta_field->label), VALUES_LABEL) ||
        CANTON_VALUE_TEXT_MAP_TAG != meta_value->which_sum ||
        !meta_value->text_map) {
      continue;
    }

    const canton_text_map_t *values = meta_value->text_map;
    for (size_t j = 0; j < values->entries_count; j++) {
      const canton_text_map_entry_t *entry = &values->entries[j];
      if (0 != strcmp(cstr(entry->key), MEMO_KEY)) {
        continue;
      }
      if (memo_seen || !entry->value ||
          CANTON_VALUE_TEXT_TAG != entry->value->which_sum) {
        return false;
      }
      memo_seen = true;
      set_memo_display(display_info, cstr(entry->value->text));
    }
  }
  return true;
}

static bool parse_display_info_from_transfer_record(
    const canton_record_t *record,
    canton_txn_display_info_t *display_info) {
  if (!record || !display_info) {
    return true;
  }
  uint16_t seen = 0;
  for (size_t i = 0; i < record->fields_count; i++) {
    canton_record_field_t *transfer_field = &record->fields[i];
    canton_value_t *transfer_value = transfer_field->value;

    if (!transfer_value) {
      continue;
    }

    if (strcmp(cstr(transfer_field->label), TRANSFER_LABEL) == 0) {
      if (!claim_display_field(transfer_value,
                               CANTON_VALUE_RECORD_TAG,
                               &seen,
                               DISPLAY_FIELD_TRANSFER) ||
          !transfer_value->record) {
        return false;
      }

      display_info->start_time = display_info->expiry_time = 0;
      display_info->has_memo = false;
      memzero(display_info->memo_display, sizeof(display_info->memo_display));
      uint16_t transfer_seen = 0;

      canton_record_t *transfer_record = transfer_value->record;
      for (size_t j = 0; j < transfer_record->fields_count; j++) {
        canton_record_field_t *display_field = &transfer_record->fields[j];
        canton_value_t *display_value = display_field->value;

        if (!display_value) {
          continue;
        }

        if (strcmp(cstr(display_field->label), SENDER_LABEL) == 0) {
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_PARTY_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_SENDER) ||
              !copy_display_string(display_info->sender_party_id,
                                   sizeof(display_info->sender_party_id),
                                   display_value->party)) {
            return false;
          }

        } else if (strcmp(cstr(display_field->label), RECEIVER_LABEL) == 0) {
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_PARTY_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_RECEIVER) ||
              !copy_display_string(display_info->receiver_party_id,
                                   sizeof(display_info->receiver_party_id),
                                   display_value->party)) {
            return false;
          }

        } else if (strcmp(cstr(display_field->label), AMOUNT_LABEL) == 0) {
          // reject what does not fit instead of showing a truncated amount
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_NUMERIC_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_AMOUNT) ||
              !copy_display_string(display_info->amount,
                                   sizeof(display_info->amount),
                                   display_value->numeric)) {
            return false;
          }
        } else if (strcmp(cstr(display_field->label), START_TIME_LABEL) == 0) {
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_TIMESTAMP_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_START_TIME)) {
            return false;
          }
          display_info->start_time = display_value->timestamp;
        } else if (strcmp(cstr(display_field->label), EXPIRY_TIME_LABEL) == 0) {
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_TIMESTAMP_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_EXPIRY_TIME)) {
            return false;
          }
          display_info->expiry_time = display_value->timestamp;
        } else if (strcmp(cstr(display_field->label), INSTRUMENT_ID_LABEL) ==
                   0) {
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_RECORD_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_INSTRUMENT_ID) ||
              !display_value->record) {
            return false;
          }
          uint16_t instrument_seen = 0;
          canton_record_t *instrument_record = display_value->record;
          for (size_t k = 0; k < instrument_record->fields_count; k++) {
            canton_record_field_t *instrument_field =
                &instrument_record->fields[k];
            canton_value_t *instrument_value = instrument_field->value;
            if (!instrument_value) {
              continue;
            }

            if (strcmp(cstr(instrument_field->label), ID_LABEL) == 0) {
              // a truncated id would be whitelisted and shown as another one
              if (!claim_display_field(instrument_value,
                                       CANTON_VALUE_TEXT_TAG,
                                       &instrument_seen,
                                       DISPLAY_FIELD_ID) ||
                  !copy_display_string(display_info->instrument.id,
                                       sizeof(display_info->instrument.id),
                                       instrument_value->text)) {
                return false;
              }
            } else if (strcmp(cstr(instrument_field->label), ADMIN_LABEL) ==
                       0) {
              if (!claim_display_field(instrument_value,
                                       CANTON_VALUE_PARTY_TAG,
                                       &instrument_seen,
                                       DISPLAY_FIELD_ADMIN) ||
                  !copy_display_string(display_info->instrument.admin,
                                       sizeof(display_info->instrument.admin),
                                       instrument_value->party)) {
                return false;
              }
            }
          }
        } else if (strcmp(cstr(display_field->label), META_LABEL) == 0) {
          // a second metadata record could carry a memo that is not shown
          if (!claim_display_field(display_value,
                                   CANTON_VALUE_RECORD_TAG,
                                   &transfer_seen,
                                   DISPLAY_FIELD_META) ||
              !display_value->record) {
            return false;
          }
          if (!parse_memo_from_meta_record(display_value->record,
                                           display_info)) {
            return false;
          }
        }
      }
    }
  }
  return true;
}

/**
 * @brief Checks if the entity name is of a pending transfer contract
 * (Amulet, Utility registry or Cantor8 registry) whose `transfer` field holds
 * the transfer details for accept, reject or withdraw transactions.
 */
static bool is_transfer_instruction_entity(const char *entity_name) {
  return strcmp(entity_name, CANTON_TRANSFER_INSTRUCTION) == 0 ||
         strcmp(entity_name, CANTON_TRANSFER_OFFER) == 0 ||
         strcmp(entity_name, CANTON_TOKEN_TRANSFER_INSTRUCTION) == 0;
}

static bool parse_display_info(const char *choice_id,
                               const canton_value_t *chosen_value,
                               bool input_contract,
                               bool create_node,
                               bool *recognized) {
  *recognized = false;
  if (!choice_id || !chosen_value) {
    return true;
  }

  // input contracts only supply the details of a transfer instruction; they
  // never decide what the transaction does
  bool instruction = is_transfer_instruction_entity(choice_id);
  if (input_contract) {
    if (!instruction) {
      return true;
    }
  } else {
    // a root create node only makes a contract (the proposals), a root
    // exercise node acts on one (transfer, tap, accept...). A name used by a
    // node of the other kind is not recognized, so the node is not shown as
    // that action.
    bool proposal = 0 == strcmp(choice_id, PREAPPROVAL_CHOICE_ID) ||
                    0 == strcmp(choice_id, MERGE_DELEGATION_PROPOSAL_CHOICE_ID);
    if (instruction || create_node != proposal) {
      return true;
    }
  }

  if (CANTON_VALUE_RECORD_TAG != chosen_value->which_sum ||
      !chosen_value->record) {
    return true;
  }
  canton_txn_display_info_t *display_info =
      &canton_txn_context->unsigned_txn.txn_display_info;

  canton_record_t *record = chosen_value->record;
  // for send, compare choice_id with TransferFactory_Transfer
  if (strcmp(choice_id, TRANSFER_CHOICE_ID) == 0) {
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_TRANSFER;
    return parse_display_info_from_transfer_record(record, display_info);
  } else if (strcmp(choice_id, TAP_CHOICE_ID) == 0) {
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_TAP;

    uint16_t seen = 0;
    for (size_t i = 0; i < record->fields_count; i++) {
      canton_record_field_t *tap_field = &record->fields[i];
      canton_value_t *tap_value = tap_field->value;

      if (!tap_value) {
        continue;
      }

      if (strcmp(cstr(tap_field->label), RECEIVER_LABEL) == 0) {
        if (!claim_display_field(tap_value,
                                 CANTON_VALUE_PARTY_TAG,
                                 &seen,
                                 DISPLAY_FIELD_RECEIVER) ||
            !copy_display_string(display_info->receiver_party_id,
                                 sizeof(display_info->receiver_party_id),
                                 tap_value->party)) {
          return false;
        }

      } else if (0 == strcmp(cstr(tap_field->label), AMOUNT_LABEL)) {
        // reject what does not fit instead of showing a truncated amount
        if (!claim_display_field(tap_value,
                                 CANTON_VALUE_NUMERIC_TAG,
                                 &seen,
                                 DISPLAY_FIELD_AMOUNT) ||
            !copy_display_string(display_info->amount,
                                 sizeof(display_info->amount),
                                 tap_value->numeric)) {
          return false;
        }
      }
    }
  } else if (is_transfer_instruction_entity(choice_id)) {
    // txn is either accept, reject or withdraw
    if (!record->has_record_id ||
        !is_transfer_instruction_entity(cstr(record->record_id.entity_name))) {
      return true;
    }
    *recognized = true;
    return parse_display_info_from_transfer_record(record, display_info);
  } else if (strcmp(choice_id, WITHDRAW_CHOICE_ID) == 0) {
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_WITHDRAW;
  } else if (strcmp(choice_id, ACCEPT_CHOICE_ID) == 0) {
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_ACCEPT;
  } else if (strcmp(choice_id, REJECT_CHOICE_ID) == 0) {
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_REJECT;
  } else if (strcmp(choice_id, PREAPPROVAL_CHOICE_ID) == 0) {
    if (!record->has_record_id || strcmp(cstr(record->record_id.entity_name),
                                         PREAPPROVAL_CHOICE_ID) != 0) {
      return true;
    }
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_PREAPPROVAL;

    uint16_t seen = 0;
    for (size_t i = 0; i < record->fields_count; i++) {
      canton_record_field_t *preapproval_field = &record->fields[i];
      canton_value_t *preapproval_value = preapproval_field->value;

      if (!preapproval_value) {
        continue;
      }

      if (strcmp(cstr(preapproval_field->label), RECEIVER_LABEL) == 0) {
        if (!claim_display_field(preapproval_value,
                                 CANTON_VALUE_PARTY_TAG,
                                 &seen,
                                 DISPLAY_FIELD_RECEIVER) ||
            !copy_display_string(display_info->receiver_party_id,
                                 sizeof(display_info->receiver_party_id),
                                 preapproval_value->party)) {
          return false;
        }
      } else if (strcmp(cstr(preapproval_field->label), PROVIDER_LABEL) == 0) {
        if (!claim_display_field(preapproval_value,
                                 CANTON_VALUE_PARTY_TAG,
                                 &seen,
                                 DISPLAY_FIELD_PROVIDER) ||
            !copy_display_string(display_info->provider_party_id,
                                 sizeof(display_info->provider_party_id),
                                 preapproval_value->party)) {
          return false;
        }
      }
    }
  } else if (strcmp(choice_id, MERGE_DELEGATION_PROPOSAL_CHOICE_ID) == 0) {
    if (!record->has_record_id ||
        strcmp(cstr(record->record_id.entity_name),
               MERGE_DELEGATION_PROPOSAL_CHOICE_ID) != 0) {
      return true;
    }
    *recognized = true;
    display_info->txn_type = CANTON_TXN_TYPE_MERGE_DELEGATION_PROPOSAL;

    uint16_t seen = 0;
    for (size_t i = 0; i < record->fields_count; i++) {
      canton_record_field_t *merge_delegation_proposal_field =
          &record->fields[i];
      canton_value_t *merge_delegation_proposal_value =
          merge_delegation_proposal_field->value;

      if (!merge_delegation_proposal_value) {
        continue;
      }

      if (strcmp(cstr(merge_delegation_proposal_field->label),
                 DELEGATION_LABEL) == 0) {
        if (!claim_display_field(merge_delegation_proposal_value,
                                 CANTON_VALUE_RECORD_TAG,
                                 &seen,
                                 DISPLAY_FIELD_DELEGATION) ||
            !merge_delegation_proposal_value->record) {
          return false;
        }

        canton_record_t *merge_delegation_proposal_record =
            merge_delegation_proposal_value->record;
        if (!merge_delegation_proposal_record->has_record_id ||
            strcmp(
                cstr(merge_delegation_proposal_record->record_id.entity_name),
                MERGE_DELEGATION_CHOICE_ID) != 0) {
          continue;
        }

        uint16_t delegation_seen = 0;
        for (size_t j = 0; j < merge_delegation_proposal_record->fields_count;
             j++) {
          canton_record_field_t *merge_delegation_field =
              &merge_delegation_proposal_record->fields[j];
          canton_value_t *merge_delegation_value =
              merge_delegation_field->value;

          if (!merge_delegation_value) {
            continue;
          }

          if (strcmp(cstr(merge_delegation_field->label), OWNER_LABEL) == 0) {
            if (!claim_display_field(merge_delegation_value,
                                     CANTON_VALUE_PARTY_TAG,
                                     &delegation_seen,
                                     DISPLAY_FIELD_OWNER) ||
                !copy_display_string(display_info->owner_party_id,
                                     sizeof(display_info->owner_party_id),
                                     merge_delegation_value->party)) {
              return false;
            }
          } else if (strcmp(cstr(merge_delegation_field->label),
                            OPERATOR_LABEL) == 0) {
            if (!claim_display_field(merge_delegation_value,
                                     CANTON_VALUE_PARTY_TAG,
                                     &delegation_seen,
                                     DISPLAY_FIELD_OPERATOR) ||
                !copy_display_string(display_info->provider_party_id,
                                     sizeof(display_info->provider_party_id),
                                     merge_delegation_value->party)) {
              return false;
            }
          }
        }
      }
    }
  }
  return true;
}

static int compare_hashes(const void *a, const void *b) {
  const canton_party_txn *party_txn_a = (const canton_party_txn *)a;
  const canton_party_txn *party_txn_b = (const canton_party_txn *)b;
  return memcmp(party_txn_a->hash, party_txn_b->hash, CANTON_HASH_SIZE);
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool parse_and_hash_canton_metadata_input_contract(
    canton_chunked_data_t *serialized_input_contract,
    canton_txn_input_contract_hash_t *input_contract_hash) {
  if (!serialized_input_contract) {
    return false;
  }
  if (!input_contract_hash) {
    canton_chunked_data_release(serialized_input_contract);
    return false;
  }

  // decode protobuf serialized input contract
  canton_metadata_input_contract_t decoded_input_contract =
      CANTON_METADATA_INPUT_CONTRACT_INIT_ZERO;
  if (!decode_canton_chunked_data(serialized_input_contract,
                                  CANTON_METADATA_INPUT_CONTRACT_FIELDS,
                                  &decoded_input_contract,
                                  sizeof(decoded_input_contract))) {
    return false;
  }

  // input contract hash: creation time + sha256(create node)
  SHA256_CTX ctx = {0};
  sha256_Init(&ctx);
  bool status = CANTON_METADATA_INPUT_CONTRACT_V1_TAG ==
                    decoded_input_contract.which_contract &&
                hash_create_node(
                    &ctx, &decoded_input_contract.v1, INPUT_CONTRACT_NODE_ID);
  if (status) {
    encode_int64(decoded_input_contract.created_at, input_contract_hash->hash);
    sha256_Final(&ctx, input_contract_hash->hash + 8);
  }

  pb_release(CANTON_METADATA_INPUT_CONTRACT_FIELDS, &decoded_input_contract);
  return status;
}

bool parse_and_hash_canton_txn_node(canton_chunked_data_t *serialized_node,
                                    canton_txn_node_hash_t *node_hash) {
  if (!serialized_node) {
    return false;
  }
  if (!node_hash) {
    canton_chunked_data_release(serialized_node);
    return false;
  }

  // decode protobuf serialized node
  canton_daml_transaction_d_node_t decoded_d_node =
      CANTON_DAML_TRANSACTION_D_NODE_INIT_ZERO;
  if (!decode_canton_chunked_data(serialized_node,
                                  CANTON_DAML_TRANSACTION_D_NODE_FIELDS,
                                  &decoded_d_node,
                                  sizeof(decoded_d_node))) {
    return false;
  }

  // node ids must be unique; entries are filled in order
  canton_unsigned_txn *ut_txn = &canton_txn_context->unsigned_txn;
  int32_t node_id = 0;
  SHA256_CTX ctx = {0};
  sha256_Init(&ctx);
  bool status =
      parse_node_id(decoded_d_node.node_id, &node_id) &&
      NULL == get_hashed_encoded_node_from_id(node_id) &&
      ut_txn->txn_node_hashes_count < ut_txn->txn_meta.nodes_count &&
      node_hash == &ut_txn->txn_node_hashes[ut_txn->txn_node_hashes_count] &&
      hash_node(&ctx, &decoded_d_node, node_id);

  if (status) {
    sha256_Final(&ctx, node_hash->hash);
    node_hash->node_id = node_id;
    node_hash->referenced = false;
    ut_txn->txn_node_hashes_count++;
  }

  pb_release(CANTON_DAML_TRANSACTION_D_NODE_FIELDS, &decoded_d_node);
  return status;
}

static bool is_signed_tree_complete(void) {
  const canton_unsigned_txn *ut_txn = &canton_txn_context->unsigned_txn;
  if (ut_txn->txn_node_hashes_count != ut_txn->txn_meta.nodes_count) {
    return false;
  }
  for (size_t i = 0; i < ut_txn->txn_node_hashes_count; i++) {
    if (!ut_txn->txn_node_hashes[i].referenced) {
      return false;
    }
  }
  return true;
}

static bool is_display_info_consistent(void) {
  const canton_unsigned_txn *ut_txn = &canton_txn_context->unsigned_txn;

  // exactly one recognized action; unknown actions are not signed blindly
  if (1 != ut_txn->root_action_count ||
      CANTON_TXN_TYPE_UNRECOGNIZED == ut_txn->txn_display_info.txn_type) {
    return false;
  }

  switch (ut_txn->txn_display_info.txn_type) {
    case CANTON_TXN_TYPE_WITHDRAW:
    case CANTON_TXN_TYPE_ACCEPT:
    case CANTON_TXN_TYPE_REJECT:
      // the details shown come from an input contract: it must be the very
      // contract the root action exercises
      return 1 == ut_txn->input_contract_action_count &&
             0 == strcmp(ut_txn->root_action_contract_id,
                         ut_txn->input_contract_action_contract_id);
    default:
      // details come from the root itself; nothing may overwrite them
      return 0 == ut_txn->input_contract_action_count;
  }
}

bool validate_and_encode_canton_unsigned_txn() {
  if (!canton_txn_context) {
    return false;
  }

  /* Initialize transaction hash context */
  SHA256_CTX transaction_hash_ctx = {0};
  sha256_Init(&transaction_hash_ctx);

  /* update prepared transaction hash purpose to transaction hash context */
  sha256_Update(&transaction_hash_ctx,
                (const uint8_t *)&PREPARED_TRANSACTION_HASH_PURPOSE,
                sizeof(PREPARED_TRANSACTION_HASH_PURPOSE));

  /* update transaction_hash with transaction version encoded as string */
  hash_string(&transaction_hash_ctx,
              canton_txn_context->unsigned_txn.txn_meta.version);

  /* update transaction_hash with: */
  /* root nodes count */
  hash_int32(&transaction_hash_ctx,
             canton_txn_context->unsigned_txn.txn_meta.roots_count);

  /* root nodes hashes */
  for (size_t i = 0; i < canton_txn_context->unsigned_txn.txn_meta.roots_count;
       i++) {
    char *root_node_id = canton_txn_context->unsigned_txn.txn_meta.roots[i];
    int32_t root_node_id_l = 0;
    // a host-declared root id may match no fetched node, or a node already
    // used as a child (or as another root)
    const canton_txn_node_hash_t *root_hash =
        parse_node_id(root_node_id, &root_node_id_l)
            ? reference_hashed_node(root_node_id_l)
            : NULL;
    if (NULL == root_hash) {
      canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                        ERROR_DATA_FLOW_INVALID_DATA);
      return false;
    }
    sha256_Update(&transaction_hash_ctx, root_hash->hash, SHA256_DIGEST_LENGTH);
  }

  /* only the tree reachable from the roots is signed: reject nodes that were
   * parsed (and possibly displayed) but are not part of it */
  if (!is_signed_tree_complete() || !is_display_info_consistent()) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_DATA);
    return false;
  }

  /* finalize transaction hash digest */
  uint8_t transaction_hash_digest[SHA256_DIGEST_LENGTH];
  sha256_Final(&transaction_hash_ctx, transaction_hash_digest);

  /* create metadata_hash_ctx */
  SHA256_CTX metadata_hash_ctx = {0};
  sha256_Init(&metadata_hash_ctx);

  /* update metadata hash with PREPARED_TRANSACTION_HASH_PURPOSE */
  sha256_Update(&metadata_hash_ctx,
                (const uint8_t *)&PREPARED_TRANSACTION_HASH_PURPOSE,
                sizeof(PREPARED_TRANSACTION_HASH_PURPOSE));

  /* update metadata hash with encoded canton metadata */
  hash_metadata(&metadata_hash_ctx,
                &canton_txn_context->unsigned_txn.canton_meta);

  /* input contract length */
  hash_int32(
      &metadata_hash_ctx,
      canton_txn_context->unsigned_txn.canton_meta.input_contracts_count);

  /* update metadata hash with input contract hashes */
  for (size_t i = 0;
       i < canton_txn_context->unsigned_txn.canton_meta.input_contracts_count;
       i++) {
    sha256_Update(
        &metadata_hash_ctx,
        canton_txn_context->unsigned_txn.input_contract_hashes[i].hash,
        CANTON_INPUT_CONTRACT_HASH_SIZE);
  }

  /* finalize metadata hash */
  uint8_t metadata_hash_digest[SHA256_DIGEST_LENGTH];
  sha256_Final(&metadata_hash_ctx, metadata_hash_digest);

  /* final encoded txn hash */
  size_t offset = 0;

  /* prepared transastion hash purpose */
  memcpy(canton_txn_context->encoded_txn + offset,
         &PREPARED_TRANSACTION_HASH_PURPOSE,
         sizeof(PREPARED_TRANSACTION_HASH_PURPOSE));
  offset += sizeof(PREPARED_TRANSACTION_HASH_PURPOSE);

  /* hashing scheme version */
  memcpy(canton_txn_context->encoded_txn + offset,
         &HASHING_SCHEME_VERSION_V2,
         sizeof(HASHING_SCHEME_VERSION_V2));
  offset += sizeof(HASHING_SCHEME_VERSION_V2);

  /* transaction hash */
  memcpy(canton_txn_context->encoded_txn + offset,
         transaction_hash_digest,
         SHA256_DIGEST_LENGTH);
  offset += SHA256_DIGEST_LENGTH;

  /* metadata hash */
  memcpy(canton_txn_context->encoded_txn + offset,
         metadata_hash_digest,
         SHA256_DIGEST_LENGTH);

  return true;
}

void sha256_canton(int32_t purpose,
                   const uint8_t *data,
                   size_t data_size,
                   uint8_t *hash) {
  // stream the data instead of copying it into a host-sized stack buffer;
  // same result as sha256_with_prefix(purpose || data)
  SHA256_CTX ctx = {0};
  sha256_Init(&ctx);
  hash_int32(&ctx, purpose);
  sha256_Update(&ctx, data, data_size);
  sha256_final_with_prefix(&ctx, hash);
}

void hash_party_txns(canton_party_txn *party_txns,
                     uint32_t party_txns_count,
                     uint8_t *hash) {
  if (!party_txns || !hash || party_txns_count == 0) {
    return;
  }

  // sort the party txns
  qsort(party_txns, party_txns_count, sizeof(canton_party_txn), compare_hashes);

  // combine the hashes of the txns
  // combined_hashes = [encoded_party_txns_count, (encoded_individual_hash_size,
  // encoded_individual_hash), ...]
  size_t encoded_int32_size = 4;
  size_t individual_hash_size = CANTON_HASH_PREFIX_SIZE + SHA256_DIGEST_LENGTH;
  size_t combined_hashes_size =
      encoded_int32_size +
      (party_txns_count * (encoded_int32_size + individual_hash_size));

  uint8_t combined_hashes[combined_hashes_size];
  memzero(combined_hashes, combined_hashes_size);

  size_t offset = 0;
  encode_int32(party_txns_count, combined_hashes + offset);
  offset += encoded_int32_size;

  for (size_t i = 0; i < party_txns_count; i++) {
    encode_int32(individual_hash_size, combined_hashes + offset);
    offset += encoded_int32_size;

    memcpy(combined_hashes + offset, party_txns[i].hash, individual_hash_size);
    offset += individual_hash_size;
  }

  sha256_canton(CANTON_MULTI_TOPOLOGY_TXNS_COMBINED_HASH_PURPOSE,
                combined_hashes,
                sizeof(combined_hashes),
                hash);
}
