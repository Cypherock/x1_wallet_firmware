/**
 * @file    inheritance_message.h
 * @author  Cypherock X1 Team
 * @brief   Format of an inheritance message before card encryption
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef INHERITANCE_MESSAGE_H
#define INHERITANCE_MESSAGE_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/
#include <stdbool.h>
#include <stdint.h>

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/**
 * Longest message data in the current format. A message is card-encrypted in
 * chunks of up to 100 bytes, each stored as 1 length byte + up to 112 bytes,
 * within ENCRYPTED_DATA_SIZE (1120). That fits 995 plaintext bytes (9 full
 * chunks and one of 95), of which the format itself takes 42.
 */
#define INHERITANCE_MESSAGE_DATA_MAX 953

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
 * @brief Builds the plaintext the card encrypts for one message.
 * @details Layout: 0xFE 0x02 || 4 random bytes || tag || length (2 bytes, big
 * endian) || data || 0xFD || SHA256(label || everything before 0xFD).
 * The card encrypts without authentication (AES-CBC, fixed IV), so on
 * decryption the hash is what shows that the plaintext is one message as it
 * was encrypted, and not chunks or blocks of other ciphertexts put together.
 *
 * @param tag Message tag (shown on the device only, or sent to the host)
 * @param data Message data
 * @param length Length of data, at most INHERITANCE_MESSAGE_DATA_MAX
 * @param out Output buffer
 * @param out_size Size of out
 * @param out_len Bytes written to out
 * @return true if the message fits and was written
 */
bool inheritance_message_build(uint8_t tag,
                               const uint8_t *data,
                               uint16_t length,
                               uint8_t *out,
                               uint16_t out_size,
                               uint16_t *out_len);

/**
 * @brief Parses a message decrypted by the card.
 * @details Accepts the current format (checked by its hash) and the earlier
 * format, tag || length || data, written by firmware before this format. For
 * the earlier format the decrypted size must be exactly the size the length
 * gives, and the data must be valid UTF-8: every message CySync encrypted is,
 * while a spliced PIN chunk (tag 0xFF) or a garbled CBC block is not.
 *
 * @param plain Decrypted message
 * @param size Size of plain
 * @param tag Message tag
 * @param data Start of the message data inside plain
 * @param length Length of the message data
 * @return true if plain is one well formed message
 */
bool inheritance_message_parse(const uint8_t *plain,
                               uint16_t size,
                               uint8_t *tag,
                               const uint8_t **data,
                               uint16_t *length);

#endif /* INHERITANCE_MESSAGE_H */
