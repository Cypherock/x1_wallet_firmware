/**
 * @file    cardano_txn_parser.h
 * @author  Cypherock X1 Team
 * @brief   Cardano transaction body parser
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef CARDANO_TXN_PARSER_H
#define CARDANO_TXN_PARSER_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cardano_context.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/* largest transaction the ledger accepts (max_tx_size protocol parameter) */
#define CARDANO_MAX_TXN_SIZE 16384

/* outputs a transaction may have to be signed */
#define CARDANO_MAX_OUTPUTS 16

/* header + payment key hash + stake key hash */
#define CARDANO_BASE_ADDR_SIZE 57
/* header + payment key hash */
#define CARDANO_ENTERPRISE_ADDR_SIZE 29

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

typedef struct {
  /* address bytes as found in the transaction */
  uint8_t raw_addr[CARDANO_BASE_ADDR_SIZE];
  size_t raw_addr_len;
  /* bech32 of raw_addr, NUL terminated */
  uint8_t receiver_addr[CARDANO_PAYMENT_ADDR_LENGTH];
  uint64_t receive_amount;
  /* the account's own change, not shown to the user */
  bool is_change;
} cardano_output;

typedef struct {
  uint64_t fees;
  cardano_output outputs[CARDANO_MAX_OUTPUTS];
  uint8_t outputs_count;
} cardano_parsed_info;

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Parses a CBOR transaction body into the parts shown to the user
 * @details Only bodies the device can show completely are accepted:
 *  - the map has inputs (0), outputs (1) and fee (2), and may have the
 *    time to live (3). Any other key, e.g. certificates, withdrawals,
 *    minting or votes, is rejected, as is a repeated key.
 *  - 1 to CARDANO_MAX_OUTPUTS outputs, each in the legacy
 *    [address, lovelace] form. Map form outputs and native tokens are
 *    rejected.
 *  - every output is a base or enterprise address of CARDANO_NETWORK_ID.
 *
 * transaction_body (Conway CDDL):
 * https://github.com/IntersectMBO/cardano-ledger/blob/9ef91412eec246062fa811513bc7e3f5d472c0fb/eras/conway/impl/cddl/data/conway.cddl#L107-L128
 * Address formats: https://cips.cardano.org/cip/CIP-0019
 * Hardware wallet restrictions on transactions:
 * https://cips.cardano.org/cip/CIP-0021
 *
 * @param[in]  txn       The CBOR transaction body
 * @param[in]  txn_size  Size of txn in bytes
 * @param[out] out       The fee and outputs of the body
 *
 * @return bool Indicating if the body was parsed and accepted
 */
bool cardano_parse_txn_body(const uint8_t *txn,
                            size_t txn_size,
                            cardano_parsed_info *out)
    __attribute__((warn_unused_result));

#endif    // CARDANO_TXN_PARSER_H
