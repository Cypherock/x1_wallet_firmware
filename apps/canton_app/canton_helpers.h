/**
 * @file    canton_helpers.h
 * @author  Cypherock X1 Team
 * @brief   Utilities api definitions for CANTON chains
 * @copyright Copyright (c) 2024 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef CANTON_HELPERS_H
#define CANTON_HELPERS_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sha2.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Verifies the derivation path.
 * @details The derivation depth is fixed at level 5. So if the depth level !=
 * 5, then this function return false indicating invalid derivation path. The
 * function supports checking derivation paths for HD wallets Types of
 * derivations: address: m/44'/6767'/0'/0/i
 *
 * @param[in] path      The derivation path as an uint32 array
 * @param[in] levels     The number of levels in the derivation path
 *
 * @return bool Indicates if the provided derivation path is valid
 * @retval true if the derivation path is valid
 * @retval false otherwise
 */
bool canton_derivation_path_guard(const uint32_t *path, uint8_t levels);

/**
 * @brief Hashes the data using SHA-256 and prepends the canton hash prefix.
 * @details The function will hash the data using SHA-256 and prepend the canton
 * hash prefix.
 *
 * @param[in] data The data to hash
 * @param[in] data_size The size of the data
 * @param[out] hash The hash of the data. Must be at least CANTON_HASH_SIZE
 * bytes.
 */
void sha256_with_prefix(const uint8_t *data, size_t data_size, uint8_t *hash);

/**
 * @brief Finalizes a SHA-256 context and prepends the canton hash prefix.
 * @details Streaming counterpart of sha256_with_prefix for data that should
 * not be copied into a single buffer first.
 *
 * @param[in] ctx The SHA-256 context holding the hashed data
 * @param[out] hash The prefixed hash. Must be at least CANTON_HASH_SIZE bytes.
 */
void sha256_final_with_prefix(SHA256_CTX *ctx, uint8_t *hash);

/**
 * @brief Extracts the payload of a serialized UntypedVersionedMessage.
 * @details The message is `bytes data = 1; int32 version = 2;`. Only a buffer
 * that is exactly the data field followed by an optional version field is
 * accepted, so the payload validated by the device is exactly the payload the
 * ledger reads from the signed bytes.
 *
 * @param[in] buf Serialized versioned message
 * @param[in] size Size of buf
 * @param[out] data Start of the payload inside buf
 * @param[out] data_size Size of the payload
 * @return true if buf has exactly that layout
 */
bool canton_get_versioned_message_data(const uint8_t *buf,
                                       uint32_t size,
                                       const uint8_t **data,
                                       uint32_t *data_size);

/**
 * @brief Checks that a topology transaction payload holds only fields the
 * device knows, each at most once.
 * @details The signed hash covers the received bytes, and the ledger acts on
 * fields the device's decoder would skip (e.g. party signing keys added in
 * newer Canton versions), so an unknown or repeated field must be rejected.
 *
 * @param[in] payload Payload of the versioned topology transaction
 * @param[in] payload_size Size of payload
 * @return true if every field is known and appears at most once
 */
bool canton_check_topology_txn_fields(const uint8_t *payload,
                                      uint32_t payload_size);

/**
 * @brief Same as canton_check_topology_txn_fields, for the v31 layout.
 *
 * @param[in] payload Payload of the versioned topology transaction
 * @param[in] payload_size Size of payload
 * @return true if every field is known and appears at most once
 */
bool canton_check_topology_txn_v31_fields(const uint8_t *payload,
                                          uint32_t payload_size);

/**
 * @brief Generates the party id string from the public key.
 *
 * @param[in] public_key The public key
 * @param[out] party_id_str The party id string
 * @return bool Indicates if the party id string was generated successfully
 * @retval true if the party id string was generated successfully
 * @retval false otherwise
 */
bool get_party_id(const uint8_t *public_key, char *party_id);

/**
 * @brief Verifies the party id derived from the public key with the given party
 * id.
 * @details The function will derive the party id from the public key and
 * compare it with the given party id.
 *
 * @param[in] public_key The public key
 * @param[in] party_id The party id to compare with
 * @return bool Indicates if the party id is valid
 * @retval true if the party id is valid
 * @retval false otherwise
 */
bool verify_party_id(uint8_t *public_key, char *party_id);

/**
 * @brief Checks that a party is Cypherock's provider party: the mainnet
 * participant or the testnet one. It hosts users' parties and is the provider
 * of their transfer preapprovals and merge delegations.
 *
 * @param[in] party_id NUL-terminated party id
 * @return bool true if the party is one of Cypherock's provider parties
 */
bool canton_is_cypherock_provider_party(const char *party_id);

/**
 * @brief Returns the raw Ed25519 key of a 44-byte serialized signing key, which
 * must be a DER SubjectPublicKeyInfo (12-byte header + 32-byte key)
 *
 * @param[in] serialized_key 44-byte serialized public key
 *
 * @return const uint8_t* The 32-byte raw key, or NULL if the header is not
 * the Ed25519 SubjectPublicKeyInfo header
 */
const uint8_t *canton_ed25519_key_from_spki(const uint8_t *serialized_key);
#endif    // CANTON_HELPERS_H