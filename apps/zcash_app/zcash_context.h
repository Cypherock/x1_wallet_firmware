/**
 * @file    zcash_context.h
 * @author  Cypherock X1 Team
 * @brief   Header file defining typedefs and MACROS for the Zcash app
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_CONTEXT_H
#define ZCASH_CONTEXT_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/
#include <stdbool.h>
#include <stdint.h>

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

// Zcash network constants (mainnet)
// Spec = Zcash Protocol Specification v2026.9.1 [NU7] (December 14, 2026),
// https://zips.z.cash/protocol/protocol.pdf ; page numbers are of this version
#define ZCASH_NAME "Zcash"
#define ZCASH_LUNIT "ZEC"
// Transparent path m/44'/coin_type'/account'/0/index: ZIP 316
// https://zips.z.cash/zip-0316#encoding-of-unified-full-incoming-viewing-keys
#define ZCASH_PURPOSE_INDEX 0x8000002C
// Gap: no Zcash doc states 133. ZIP 32 says use the SLIP 44 constants
// (https://zips.z.cash/zip-0032#key-path-levels); SLIP 44 lists Zcash as 133.
#define ZCASH_COIN_INDEX 0x80000085
// Spec section 5.6.1.1 "Transparent Addresses", p.120: [0x1C, 0xB8] P2PKH (t1)
#define ZCASH_P2PKH_ADDR_VER 0x1CB8
// Spec section 5.6.1.1 "Transparent Addresses", p.120: [0x1C, 0xBD] P2SH (t3)
#define ZCASH_P2SH_ADDR_VER 0x1CBD
// Gap: no Zcash doc states these version bytes. ZIP 316 says a transparent
// account key is the BIP 32 extended public key ("Serialization format"),
// https://zips.z.cash/zip-0316#encoding-of-unified-full-incoming-viewing-keys ;
// 0x0488B21E (xpub, mainnet public) is defined only in BIP 32.
#define ZCASH_XPUB_VER 0x0488B21E
// Mainnet UA HRP prior to Revision 2: https://zips.z.cash/zip-0316#revisions
#define ZCASH_UA_HRP "u"
#define ZCASH_ZATOSHI_PER_ZEC 100000000
#define ZCASH_MAX_MONEY 2100000000000000ULL    // 21M ZEC in zatoshi

// Derivation path depths
#define ZCASH_ACC_XPUB_DEPTH 3
#define ZCASH_ACC_ADDR_DEPTH 5

// Transaction format (ZIP 225 v5 and NU7 v6)
// v5: https://zips.z.cash/zip-0225#transaction-format
// v6: https://zips.z.cash/zip-0229#transactionformat
// Version group ids: Spec section 7.1.2 "Transaction Consensus Rules", p.133
#define ZCASH_TXN_V5 5
#define ZCASH_TXN_V6 6
#define ZCASH_TXN_V5_HEADER 0x80000005
#define ZCASH_TXN_V5_VERSION_GROUP_ID 0x26A7270A
#define ZCASH_TXN_V6_HEADER 0x80000006
#define ZCASH_TXN_V6_VERSION_GROUP_ID 0xD884B698
// https://zips.z.cash/zip-0244#s-2a-hash-type
#define ZCASH_SIGHASH_ALL 0x01
// Spec section 7.1.2 "Transaction Consensus Rules", p.135: "nExpiryHeight MUST
// be less than or equal to 499999999 for non-coinbase transactions"; a zero
// nExpiryHeight never expires
#define ZCASH_MAX_EXPIRY_HEIGHT 499999999
// The consensus branch id comes from the host with a server signature over
// prefix || branch id (4 bytes BE) || a nonce the device issued for this flow
#define ZCASH_BRANCH_ID_GRANT_PREFIX "zec-bid/v1"
#define ZCASH_BRANCH_ID_GRANT_PREFIX_SIZE                                      \
  (sizeof(ZCASH_BRANCH_ID_GRANT_PREFIX) - 1)
#define ZCASH_NONCE_SIZE 32

// Ironwood action: cv nf rk cmx epk (32 each), enc 580, out 80
// Ironwood actions use the OrchardAction encoding, 820 bytes each:
// https://zips.z.cash/zip-0229#transactionformat ; field sizes:
// https://zips.z.cash/zip-0225#orchard-action-description-orchardaction
#define ZCASH_ACTION_SIZE 820
#define ZCASH_ENC_CIPHERTEXT_SIZE 580
#define ZCASH_OUT_CIPHERTEXT_SIZE 80
// Ironwood note plaintext (ZIP 2005 V3): lead 1, d 11, v 8, rseed 32, memo 512
// Lead byte 0x03: Spec section 3.2.1 "Note Plaintexts and Memo Fields", p.17;
// layout: Spec section 5.5 "Encodings of Note Plaintexts and Memo Fields",
// p.119
#define ZCASH_IRONWOOD_NOTE_LEAD 0x03
#define ZCASH_NOTE_PLAINTEXT_SIZE 564
#define ZCASH_RSEED_SIZE 32

// Transaction limits
#define ZCASH_MAX_INPUTS 200    // Referred from Btc
#define ZCASH_MAX_OUTPUTS 200
#define ZCASH_MAX_UTXO_SUM ((ZCASH_MAX_INPUTS + ZCASH_MAX_OUTPUTS) / 2)
#define ZCASH_MAX_SHIELDED_OUTPUTS 2
#define ZCASH_MAX_IRONWOOD_ACTIONS 16

// Fee above which the user gets an extra warning, in zatoshi (0.001 ZEC)
#define ZCASH_FEE_WARN_THRESHOLD 100000

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

#endif /* ZCASH_CONTEXT_H */
