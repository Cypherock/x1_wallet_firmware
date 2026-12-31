/**
 * @file    reconstruct_wallet_flow.h
 * @author  Cypherock X1 Team
 * @brief   Header file for the reconstruct wallet seed flow
 * @copyright Copyright (c) 2023 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef RECONSTRUCT_SEED_FLOW_H
#define RECONSTRUCT_SEED_FLOW_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/
#include <stdbool.h>
#include <stdint.h>

#include "wallet.h"
#include "wallet_list.h"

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
 * @brief This API executes the wallet seed reconstruction flow on the device
 * and returns the seed.
 * @details This function takes user inputs based wallet configuration
 * corresponding to wallet with wallet_id, reads the wallet shares from the X1
 * vault flash and any 1 X1 card, and reconstructs each seed using Shamir
 * reconstruction. The function informs the host in case of any early exit or
 * card abort errors
 *
 * @param wallet_id The wallet_id of the wallet which needs to be reconstructed
 * @param seed_out Pointer to buffer where the seed will be copied after
 * regeneration
 * @param reject_cb Callback to execute if there is any rejection during PIN or
 * passphrase input occurs, or a card abort error occurs
 * @return true If the reconstruction flow completed successfully and buffer
 * pointed by seed_out is filled with the seed
 * @return false If the reconstruction flow could not be completed
 */
bool reconstruct_seed(const uint8_t *wallet_id,
                      uint8_t *seed_out,
                      rejection_cb *reject_cb);

/**
 * This function takes a wallet ID as input and a 2D array buffer to populate
 * mnemonics to. It reconstructs a secret using for the associated wallet, and
 * returns the number of mnemonics in the wallet.
 *
 * @param wallet_id A pointer to an array of uint8_t representing the wallet ID.
 * @param mnemonic_list A 2-dimensional buffer to store mnemonics to.
 *
 * @return number of nmemonics for the wallet for success, else 0
 */
uint8_t reconstruct_mnemonics(
    const uint8_t *wallet_id,
    char mnemonic_list[MAX_NUMBER_OF_MNEMONIC_WORDS][MAX_MNEMONIC_WORD_LENGTH]);

bool reconstruct_seed_without_passphrase(const uint8_t *wallet_id,
                                         uint8_t *seed_out,
                                         rejection_cb *reject_cb);

/**
 * @brief Reconstructs Sia seed from wallet mnemonic using Blake2b derivation
 * @details This function retrieves the mnemonic from secure storage and
 * converts it to a Sia-compatible seed using Blake2b hashing instead of
 * standard BIP39. Supports 12, 18, and 24 word mnemonics. The resulting seed is
 * always 32 bytes.
 *
 * Process:
 * 1. Retrieve mnemonic from secure element
 * 2. Convert mnemonic to entropy bits
 * 3. Extract entropy bytes (16/24/32 depending on word count)
 * 4. Apply Blake2b hash to generate 32-byte seed
 *
 * @param[in] wallet_id Unique identifier for the wallet (32 bytes)
 * @param[out] seed_out Buffer to store the resulting 32-byte seed
 * @param[in] reject_cb Callback function for error handling and user rejection
 *
 * @return bool True if seed reconstruction was successful, false otherwise
 * @retval true Mnemonic was successfully retrieved and converted to seed
 * @retval false Failed due to invalid wallet_id, user rejection, invalid
 * mnemonic, unsupported word count, or Blake2b computation error
 */
bool reconstruct_sia_seed(const uint8_t *wallet_id,
                          uint8_t *seed_out,
                          rejection_cb *reject_cb);

/**
 * @brief Reconstructs the Cardano root secret with the Icarus scheme (CIP-3)
 * @details The secret comes from the mnemonic entropy (without the checksum
 * bits) and the wallet passphrase through PBKDF2-HMAC-SHA512, as Yoroi, Eternl,
 * Lace and Daedalus do. It is not derived from the BIP39 seed.
 * See https://github.com/cardano-foundation/CIPs/blob/master/CIP-0003/Icarus.md
 * The checksum byte of 24 word mnemonics is dropped, which is the fixed
 * "Icarus" and not the "Icarus-Trezor" variant described there.
 *
 * @param[in] wallet_id Unique identifier for the wallet (32 bytes)
 * @param[out] secret_out Buffer for the 96 byte root secret
 * (CARDANO_SECRET_LENGTH)
 * @param[in] reject_cb Callback function for error handling and user rejection
 *
 * @return bool True if the secret was generated, false otherwise
 */
bool reconstruct_cardano_icarus_secret(const uint8_t *wallet_id,
                                       uint8_t *secret_out,
                                       rejection_cb *reject_cb);

#endif /* RECONSTRUCT_SEED_FLOW_H */
