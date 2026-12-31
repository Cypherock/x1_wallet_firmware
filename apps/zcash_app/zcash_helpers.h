/**
 * @file    zcash_helpers.h
 * @author  Cypherock X1 Team
 * @brief   Utilities specific to Zcash chain
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_HELPERS_H
#define ZCASH_HELPERS_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bip32.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

// base58check of the 2-byte prefix + hash160 is at most 35 characters
#define ZCASH_ADDRESS_SIZE 36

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
 * @brief Generates xpub for the specified path, curve and version
 * @details The function generates the xpub for the specified path, curve and
 * version. The function does not perform any check on the path, the caller
 * is expected to validate the path before calling this function.
 * The account xpub (m/44'/133'/account') is the transparent account key of
 * https://zips.z.cash/zip-0316#encoding-of-unified-full-incoming-viewing-keys
 * Gap: no Zcash doc states the xpub version bytes, see ZCASH_XPUB_VER.
 *
 * @param[in] path         The derivation path to the node
 * @param[in] path_length  The length of the derivation path
 * @param[in] curve        The curve to use for deriving the node
 * @param[in] seed         The seed to use for deriving the node
 * @param[in] version      The version of the xpub to be generated
 * @param[out] str         The output buffer to store the xpub, should be at
 * least XPUB_SIZE long
 *
 * @return bool Indicating if the xpub was successfully generated
 */
bool zcash_generate_xpub(const uint32_t *path,
                         size_t path_length,
                         const char *curve,
                         const uint8_t *seed,
                         uint32_t version,
                         char *str);

/**
 * @brief Verifies the derivation path.
 * @details The derivation depth is fixed at level 3 (account) or level 5
 * (address). Only BIP-44 purpose (44') and the configured coin index are
 * accepted. The account index is hardened, change and address indices are
 * non-hardened and change index is either 0 or 1.
 * Path m/44'/coin_type'/account'/change/index: ZIP 316
 * https://zips.z.cash/zip-0316#encoding-of-unified-full-incoming-viewing-keys
 * and https://zips.z.cash/zip-0032#key-path-levels
 * Gap: no Zcash doc states coin_type 133, see ZCASH_COIN_INDEX.
 *
 * @param[in] path      The derivation path as an uint32 array
 * @param[in] depth     The number of levels in the derivation path
 *
 * @return bool Indicates if the provided derivation path is valid
 * @retval true if the derivation path is valid
 * @retval false otherwise
 */
bool zcash_derivation_path_guard(const uint32_t *path, uint32_t depth);

/**
 * @brief Formats the provided value in zatoshi to ZEC with the unit name.
 *
 * @param[in] value_in_zat The value in zatoshi to be formatted
 * @param[out] msg The output buffer for the formatted string
 * @param[in] msg_len The size of the output buffer
 */
void zcash_format_value(uint64_t value_in_zat, char *msg, size_t msg_len);

/**
 * @brief Encodes the transparent P2PKH address (t-address) of the node.
 * @details Base58Check of [0x1C, 0xB8] and RIPEMD-160(SHA-256(compressed
 * public key)). Refer Zcash Protocol Spec v2026.9.1 [NU7], section 5.6.1.1
 * "Transparent Addresses", p.120, https://zips.z.cash/protocol/protocol.pdf
 *
 * @param[in] node The node with the public key filled
 * @param[out] address The output buffer, at least ZCASH_ADDRESS_SIZE long
 *
 * @return size_t Length of the encoded address
 * @retval 0 If the encoding failed
 */
size_t zcash_get_address(const HDNode *node, char *address);

#endif /* ZCASH_HELPERS_H */
