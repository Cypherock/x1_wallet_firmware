/**
 * @file    zcash_ua.h
 * @author  Cypherock X1 Team
 * @brief   Unified address (ZIP 316) decoding for Zcash
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_UA_H
#define ZCASH_UA_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

#define ZCASH_DIVERSIFIER_SIZE 11
#define ZCASH_PK_D_SIZE 32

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
 * @brief Extracts the Orchard receiver of a unified address (ZIP 316).
 * @details Decodes bech32m with the network HRP (ZCASH_UA_HRP), reverses
 * F4Jumble, checks the HRP padding and parses the receivers in ascending
 * typecode order. The Orchard receiver (typecode 0x03) is required.
 * Decoding steps (Bech32m without the 90-character limit, F4Jumble^-1, remove
 * the 16-byte HRP padding or reject): https://zips.z.cash/zip-0316 section
 * #encoding-of-unified-addresses. F4Jumble: ZIP 316 section #jumbling.
 * HRP "u" is the Mainnet UA prior to Revision 2: ZIP 316 section #revisions.
 * Revision 2 HRPs ("zu", "tu") are not accepted.
 * Orchard raw address = d (11 bytes) || repr_P(pk_d) (32 bytes): Zcash Protocol
 * Spec v2026.9.1 [NU7], section 5.6.4.2 "Orchard Raw Payment Addresses",
 * p.125, https://zips.z.cash/protocol/protocol.pdf
 *
 * @param[in] ua The unified address, a NULL terminated string
 * @param[out] d The diversifier, ZCASH_DIVERSIFIER_SIZE bytes
 * @param[out] pk_d The diversified transmission key, ZCASH_PK_D_SIZE bytes
 *
 * @return bool Indicating if the address is a valid unified address with an
 * Orchard receiver
 */
bool zcash_ua_get_orchard_receiver(const char *ua, uint8_t *d, uint8_t *pk_d);

#endif /* ZCASH_UA_H */
