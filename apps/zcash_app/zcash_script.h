/**
 * @file    zcash_script.h
 * @author  Cypherock X1 Team
 * @brief   Zcash transparent script helpers
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_SCRIPT_H
#define ZCASH_SCRIPT_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "btc_script.h"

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
 * @brief Returns the type of the script. Zcash transparent supports only
 * P2PKH and P2SH, every other script is reported as non-standard.
 *
 * @param script Reference to the script
 * @param script_len Length of the script
 *
 * @return btc_script_type_e SCRIPT_TYPE_P2PKH, SCRIPT_TYPE_P2SH or
 * SCRIPT_TYPE_NONSTANDARD
 */
btc_script_type_e zcash_get_script_type(const uint8_t *script,
                                        size_t script_len);

/**
 * @brief Encodes the address of the scriptPubKey with the 2-byte Zcash
 * prefix
 * @details [0x1C, 0xB8] for P2PKH (t1), [0x1C, 0xBD] for P2SH (t3). Refer
 * Zcash Protocol Spec v2026.9.1 [NU7], section 5.6.1.1 "Transparent
 * Addresses", p.120, https://zips.z.cash/protocol/protocol.pdf
 *
 * @param script Reference to the scriptPubKey
 * @param script_len Length of the scriptPubKey
 * @param addr Output buffer for the null-terminated address
 * @param out_len Size of the output buffer
 *
 * @return int Length of the address on success, negative on failure
 * @retval -2 If the script is not standard
 * @retval -3 If the encoding failed
 */
int zcash_get_script_pub_address(const uint8_t *script,
                                 size_t script_len,
                                 char *addr,
                                 int out_len);

/**
 * @brief Checks if the P2PKH scriptPubKey locks to the provided public key
 *
 * @param script Reference to the scriptPubKey
 * @param script_len Length of the scriptPubKey
 * @param public_key Compressed public key (33 bytes)
 *
 * @return bool Indicating if the script matches the public key
 */
bool zcash_check_script_address(const uint8_t *script,
                                size_t script_len,
                                const uint8_t *public_key);

#endif /* ZCASH_SCRIPT_H */
