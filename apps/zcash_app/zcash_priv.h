/**
 * @file    zcash_priv.h
 * @author  Cypherock X1 Team
 * @brief   Support for zcash app internal to this app
 * @details
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_PRIV_H
#define ZCASH_PRIV_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <zcash/core.pb.h>

#include "zcash_context.h"
#include "zcash_note.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/**
 * @brief ZIP 244 digests shared by the signature hash of every input
 * @details Refer https://zips.z.cash/zip-0244
 */
typedef struct {
  bool filled;
  uint8_t header[32];
  uint8_t prevouts[32];
  uint8_t sequence[32];
  uint8_t outputs[32];
  uint8_t amounts[32];
  uint8_t scripts[32];
  // v6 only: digest of the Ironwood bundle (ZTxIdIronwd_H_v6)
  uint8_t ironwood[32];
} zcash_digest_cache_t;

typedef struct {
  pb_byte_t prev_txn_hash[32];
  uint32_t prev_output_index;
  uint64_t value;
  zcash_sign_txn_input_script_pub_key_t script_pub_key;
  uint32_t sequence;
  uint32_t change_index;
  uint32_t address_index;
} zcash_txn_input_t;

/**
 * @brief Struct to store details of Unsigned Transaction.
 * @details The structure sufficiently describes the transaction to be signed.
 * Transparent part follows ZIP 225 (v5); v6 adds an output-only Ironwood
 * bundle whose digest is computed while streaming it from the host.
 */
typedef struct {
  /**
   * The structure holds the wallet information of the transaction.
   * @note Populated by handle_initiate_query()
   */
  zcash_sign_txn_initiate_request_t init_info;
  // issued in handle_initiate_query(); the server signs the branch id with it
  uint8_t branch_id_nonce[ZCASH_NONCE_SIZE];
  /**
   * The structure holds the top-level simple datatypes of the transaction.
   * @note Populated by fetch_transaction_meta()
   */
  zcash_sign_txn_metadata_t metadata;
  // Populated by zcash_init_digest_cache() and fetch_ironwood_bundle()
  zcash_digest_cache_t digest_cache;

  /**
   * The structure holds the transparent outputs of the transaction.
   * @note Populated by fetch_valid_output()
   */
  zcash_sign_txn_output_t *outputs;
  /**
   * The structure holds the transparent inputs of the transaction.
   * @note Populated by fetch_valid_input()
   */
  zcash_txn_input_t *inputs;
  /**
   * The structure holds the shielded (Ironwood) outputs declared by the host.
   * @note Populated by fetch_shielded_output()
   */
  zcash_sign_txn_shielded_output_t *shielded_outputs;
  // value balance of the Ironwood bundle; <= 0 as it only has outputs
  int64_t value_balance;
  // the actions of the declared shielded outputs, captured from the bundle
  zcash_ironwood_action_t actions[ZCASH_MAX_SHIELDED_OUTPUTS];
  // track change output in the list of outputs for quick access
  int change_output_idx;
} zcash_txn_context_t;

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Handler for zcash account xpub export.
 * @details This flow expects ZCASH_GET_XPUBS_REQUEST_INITIATE_TAG as initial
 * query, otherwise the flow is aborted
 *
 * @param query Reference to the decoded query struct from the host app
 */
void zcash_get_xpub(zcash_query_t *query);

/**
 * @brief Handler for zcash public key derivation.
 * @details This flow expects ZCASH_GET_PUBLIC_KEY_REQUEST_INITIATE_TAG as
 * initial query, otherwise the flow is aborted
 *
 * @param query object for address public key query
 */
void zcash_get_pub_key(zcash_query_t *query);

/**
 * @brief Handler for zcash transaction signing
 * @details This flow expects ZCASH_SIGN_TXN_REQUEST_INITIATE_TAG as initial
 * query, otherwise the flow is aborted
 *
 * @param query object for sign transaction query
 */
void zcash_sign_transaction(zcash_query_t *query);

#endif /* ZCASH_PRIV_H */
