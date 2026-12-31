/**
 * @file    solana_txn_helpers.c
 * @author  Cypherock X1 Team
 * @brief   Helper implementation for interpreting and signing Solana
 *          transactions
 * @copyright Copyright (c) 2023 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2023 by HODL TECH PTE LTD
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

#include "solana_txn_helpers.h"

#include <stdlib.h>
#include <string.h>

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

// tag(4) + base(32) + seed length(8), followed by the seed bytes
#define SOLANA_WITH_SEED_HEADER_LENGTH (4 + SOLANA_ACCOUNT_ADDRESS_LENGTH + 8)
// tag(4) + Authorized{staker, withdrawer} + Lockup{unix_timestamp:8, epoch:8,
// custodian:32}
#define SOLANA_STAKE_INITIALIZE_DATA_LENGTH                                    \
  (4 + (2 * SOLANA_ACCOUNT_ADDRESS_LENGTH) + 8 + 8 +                           \
   SOLANA_ACCOUNT_ADDRESS_LENGTH)

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

/**
 * Resolves the account at position `pos` of an instruction's account list,
 * checking both the position and the account index it holds.
 */
static bool get_instruction_account(const solana_unsigned_txn *utxn,
                                    const solana_instruction *instruction,
                                    uint16_t pos,
                                    uint8_t **account) {
  if (pos >= instruction->account_addresses_index_count ||
      instruction->account_addresses_index[pos] >=
          utxn->account_addresses_count) {
    return false;
  }
  *account =
      utxn->account_addresses + (instruction->account_addresses_index[pos] *
                                 SOLANA_ACCOUNT_ADDRESS_LENGTH);
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/
uint16_t get_compact_array_size(const uint8_t *data,
                                uint32_t remaining,
                                uint16_t *size,
                                int *error) {
  uint16_t offset = 0;
  uint32_t value = 0;
  *error = 0;
  *size = 0;

  // compact-u16: up to 3 bytes, 7 bits each, high bit set when more follow
  while (true) {
    if (offset >= remaining) {
      *error = SOL_D_READ_SIZE_MISMATCH;
      return offset;
    }
    uint8_t byte = *(data + offset);
    value |= (uint32_t)(byte & 0x7F) << (offset * 7);
    offset++;
    if (0 == (byte & 0x80)) {
      break;
    }
    if (3 == offset) {
      // a third byte can not announce a fourth
      *error = SOL_D_COMPACT_U16_OVERFLOW;
      return offset;
    }
  }

  if (value > UINT16_MAX)
    *error = SOL_D_COMPACT_U16_OVERFLOW;    // overflow

  *size = value;
  return offset;
}

int solana_byte_array_to_unsigned_txn(uint8_t *byte_array,
                                      uint16_t byte_array_size,
                                      solana_unsigned_txn *utxn,
                                      solana_txn_extra_data *extra_data) {
  if (byte_array == NULL || utxn == NULL)
    return SOL_ERROR;
  memzero(utxn, sizeof(solana_unsigned_txn));

  // uint32_t so host-sized counts cannot wrap the offset past the bound checks
  uint32_t offset = 0;
  int error = 0;
  bool is_versioned = false;

  // a set high bit marks a versioned message; only v0 (0x80) is parsed here.
  // Any other version (e.g. v1, 0x81) has a different layout and would be
  // shown as one transaction while the network executes another
  if (byte_array_size > 0 &&
      0 != (byte_array[0] & SOLANA_VERSIONED_MSG_PREFIX)) {
    if (byte_array[0] != SOLANA_VERSIONED_MSG_PREFIX)
      return SOL_V_UNSUPPORTED_VERSIONED_TXN;
    is_versioned = true;
    offset += 1;
  }

  // Message header
  if (offset + 3 > byte_array_size)
    return SOL_D_READ_SIZE_MISMATCH;
  utxn->required_signatures_count = *(byte_array + offset++);
  utxn->read_only_accounts_require_signature_count = *(byte_array + offset++);
  utxn->read_only_accounts_not_require_signature_count =
      *(byte_array + offset++);

  // Account addresses
  offset += get_compact_array_size(
      byte_array + offset,
      offset < byte_array_size ? byte_array_size - offset : 0,
      &(utxn->account_addresses_count),
      &error);
  if (error != SOL_OK)
    return error;
  if (utxn->account_addresses_count == 0)
    return SOL_D_MIN_LENGTH;
  // the fee payer (first account) must be a writable signer, and the signer
  // and read-only counts must fit in the account list
  if (0 == utxn->required_signatures_count ||
      utxn->required_signatures_count > utxn->account_addresses_count ||
      utxn->read_only_accounts_require_signature_count >=
          utxn->required_signatures_count ||
      utxn->read_only_accounts_not_require_signature_count >
          utxn->account_addresses_count - utxn->required_signatures_count)
    return SOL_D_READ_SIZE_MISMATCH;

  utxn->account_addresses = byte_array + offset;
  offset += utxn->account_addresses_count * SOLANA_ACCOUNT_ADDRESS_LENGTH;

  // Blockhash
  utxn->blockhash = byte_array + offset;
  offset += SOLANA_BLOCKHASH_LENGTH;
  if (offset > byte_array_size)
    return SOL_D_READ_SIZE_MISMATCH;

  // Instructions
  offset += get_compact_array_size(
      byte_array + offset,
      offset < byte_array_size ? byte_array_size - offset : 0,
      &(utxn->instructions_count),
      &error);
  if (error != SOL_OK)
    return error;
  if (utxn->instructions_count == 0)
    return SOL_D_MIN_LENGTH;
  if (utxn->instructions_count > SOLANA_MAX_INSTRUCTION_COUNT)
    return SOL_V_UNSUPPORTED_INSTRUCTION_COUNT;

  utxn->instruction = (solana_instruction *)malloc(utxn->instructions_count *
                                                   sizeof(solana_instruction));
  if (utxn->instruction == NULL)
    return SOL_ALLOCATION_FAILED;
  memzero(utxn->instruction,
          utxn->instructions_count * sizeof(solana_instruction));

  // prepare list of supported program ids
  uint8_t system_program_id[SOLANA_PROGRAM_ID_COUNT]
                           [SOLANA_ACCOUNT_ADDRESS_LENGTH];
  // Set System instruction address for SOL transfer
  memzero(system_program_id[SOLANA_SOL_TRANSFER_PROGRAM_ID_INDEX],
          SOLANA_ACCOUNT_ADDRESS_LENGTH);
  // Set System instruction address for Token Program
  hex_string_to_byte_array(SOLANA_TOKEN_PROGRAM_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           system_program_id[SOLANA_TOKEN_PROGRAM_ID_INDEX]);
  // Set Associated Token Program address
  hex_string_to_byte_array(
      SOLANA_ASSOCIATED_TOKEN_PROGRAM_ADDRESS,
      SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
      system_program_id[SOLANA_ASSOCIATED_TOKEN_PROGRAM_ID_INDEX]);
  // Set Compute Budget Program address
  hex_string_to_byte_array(
      SOLANA_COMPUTE_BUDGET_PROGRAM_ADDRESS,
      SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
      system_program_id[SOLANA_COMPUTE_BUDGET_PROGRAM_ID_INDEX]);
  // Set Stake Program address
  hex_string_to_byte_array(SOLANA_STAKE_PROGRAM_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX]);

  extra_data->compute_unit_limit =
      extra_data->compute_unit_price_micro_lamports = 0;
  extra_data->is_stake_operation = false;
  extra_data->is_deactivate_operation = false;
  extra_data->create_account_with_seed_instruction_index = -1;
  extra_data->stake_initialize_instruction_index = -1;
  extra_data->stake_delegate_instruction_index = -1;
  extra_data->split_instruction_index = -1;
  extra_data->deactivate_instruction_count = 0;
  bool allocate_with_seed_seen = false;
  extra_data->is_token_transfer = false;
  bool compute_unit_limit_seen = false;
  uint16_t compute_budget_instruction_count = 0;

  for (int i = 0; i < utxn->instructions_count; i++) {
    if (offset >= byte_array_size)
      return SOL_D_READ_SIZE_MISMATCH;
    utxn->instruction[i].program_id_index = *(byte_array + offset++);

    offset += get_compact_array_size(
        byte_array + offset,
        offset < byte_array_size ? byte_array_size - offset : 0,
        &(utxn->instruction[i].account_addresses_index_count),
        &error);
    if (error != SOL_OK)
      return error;

    utxn->instruction[i].account_addresses_index = byte_array + offset;
    offset += utxn->instruction[i].account_addresses_index_count;
    offset += get_compact_array_size(
        byte_array + offset,
        offset < byte_array_size ? byte_array_size - offset : 0,
        &(utxn->instruction[i].opaque_data_length),
        &error);
    if (error != SOL_OK)
      return error;

    utxn->instruction[i].opaque_data = byte_array + offset;
    offset += utxn->instruction[i].opaque_data_length;
    if (offset > byte_array_size)
      return SOL_D_READ_SIZE_MISMATCH;
    if (utxn->instruction[i].program_id_index >= utxn->account_addresses_count)
      return SOL_V_INDEX_OUT_OF_RANGE;

    if (memcmp(utxn->account_addresses + utxn->instruction[i].program_id_index *
                                             SOLANA_ACCOUNT_ADDRESS_LENGTH,
               system_program_id[SOLANA_SOL_TRANSFER_PROGRAM_ID_INDEX],
               SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      // every system instruction starts with a 4-byte tag
      if (utxn->instruction[i].account_addresses_index_count == 0 ||
          utxn->instruction[i].opaque_data_length < 4)
        return SOL_D_MIN_LENGTH;

      extra_data->is_token_transfer = false;    // System

      uint32_t instruction_enum =
          U32_READ_LE_ARRAY(utxn->instruction[i].opaque_data);

      switch (instruction_enum) {
        case SSI_TRANSFER:    // transfer instruction
          // need 2 valid account indices and 4-byte enum +
          // 8-byte lamports of opaque data before dereferencing.
          if (utxn->instruction[i].account_addresses_index_count < 2 ||
              utxn->instruction[i].opaque_data_length < 12 ||
              *(utxn->instruction[i].account_addresses_index + 0) >=
                  utxn->account_addresses_count ||
              *(utxn->instruction[i].account_addresses_index + 1) >=
                  utxn->account_addresses_count)
            return SOL_V_INDEX_OUT_OF_RANGE;

          extra_data->transfer_instruction_index = i;
          utxn->instruction[i].program.transfer.funding_account =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 0) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer.recipient_account =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 1) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer.lamports =
              U64_READ_LE_ARRAY(utxn->instruction[i].opaque_data + 4);
          break;

        case SSI_CREATE_ACCOUNT_WITH_SEED: {
          if (extra_data->create_account_with_seed_instruction_index != -1)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;

          solana_instruction *ins = &utxn->instruction[i];
          solana_create_account_with_seed_data *cas =
              &ins->program.create_account_with_seed;
          // 0: from_account, 1: new_account, 2: base_account optional as per
          // spec when base == from_account, may or maynot be present
          if (!get_instruction_account(utxn, ins, 0, &cas->from_account) ||
              !get_instruction_account(utxn, ins, 1, &cas->new_account))
            return SOL_V_INDEX_OUT_OF_RANGE;
          if (ins->account_addresses_index_count >= 3) {
            if (!get_instruction_account(utxn, ins, 2, &cas->base_account))
              return SOL_V_INDEX_OUT_OF_RANGE;
          } else {
            cas->base_account = cas->from_account;
          }

          if (ins->opaque_data_length < SOLANA_WITH_SEED_HEADER_LENGTH)
            return SOL_D_MIN_LENGTH;
          uint64_t seed_len = (uint64_t)U64_READ_LE_ARRAY(
              ins->opaque_data + 4 + SOLANA_ACCOUNT_ADDRESS_LENGTH);
          if (seed_len > 32)
            return SOL_D_READ_SIZE_MISMATCH;
          uint32_t after_seed = SOLANA_WITH_SEED_HEADER_LENGTH + seed_len;
          // lamports(8) + space(8) + owner(32)
          if (ins->opaque_data_length <
              after_seed + 16 + SOLANA_ACCOUNT_ADDRESS_LENGTH)
            return SOL_D_MIN_LENGTH;

          extra_data->transfer_instruction_index = i;
          extra_data->is_stake_operation = true;
          extra_data->create_account_with_seed_instruction_index = i;

          cas->base = ins->opaque_data + 4;
          cas->lamports = U64_READ_LE_ARRAY(ins->opaque_data + after_seed);
          // then we have 8 bytes of "space"
          cas->owner = ins->opaque_data + after_seed + 16;
          break;
        }

        case SSI_ALLOCATE_WITH_SEED: {
          if (allocate_with_seed_seen)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;

          solana_instruction *ins = &utxn->instruction[i];
          solana_allocate_with_seed_data *aws =
              &ins->program.allocate_with_seed;
          // 0: new_account, 1: base_account
          if (!get_instruction_account(utxn, ins, 0, &aws->new_account) ||
              !get_instruction_account(utxn, ins, 1, &aws->base_account))
            return SOL_V_INDEX_OUT_OF_RANGE;

          if (ins->opaque_data_length < SOLANA_WITH_SEED_HEADER_LENGTH)
            return SOL_D_MIN_LENGTH;
          uint64_t seed_len = (uint64_t)U64_READ_LE_ARRAY(
              ins->opaque_data + 4 + SOLANA_ACCOUNT_ADDRESS_LENGTH);
          if (seed_len > 32)
            return SOL_D_READ_SIZE_MISMATCH;
          uint32_t after_seed = SOLANA_WITH_SEED_HEADER_LENGTH + seed_len;
          // space(8) + owner(32)
          if (ins->opaque_data_length <
              after_seed + 8 + SOLANA_ACCOUNT_ADDRESS_LENGTH)
            return SOL_D_MIN_LENGTH;

          extra_data->is_stake_operation = true;
          extra_data->is_deactivate_operation = true;
          allocate_with_seed_seen = true;

          ins->parsed_kind = SOLANA_PARSED_ALLOCATE_WITH_SEED;
          aws->base = ins->opaque_data + 4;
          // then we have 8 bytes of "space"
          aws->owner = ins->opaque_data + after_seed + 8;
          break;
        }

        default:
          break;
      }
    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_TOKEN_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      if (utxn->instruction[i].account_addresses_index_count == 0 ||
          utxn->instruction[i].opaque_data_length == 0)
        return SOL_D_MIN_LENGTH;

      extra_data->transfer_instruction_index = i;
      extra_data->is_token_transfer = true;    // SPL Token

      uint8_t instruction_enum = *(utxn->instruction[i].opaque_data);

      switch (instruction_enum) {
        case STPI_TRANSFER_CHECKED:    // transfer checked instruction
          // need 4 valid account indices and 1-byte enum +
          // 8-byte amount + 1-byte decimals of opaque data.
          if (utxn->instruction[i].account_addresses_index_count < 4 ||
              utxn->instruction[i].opaque_data_length < 10 ||
              *(utxn->instruction[i].account_addresses_index + 0) >=
                  utxn->account_addresses_count ||
              *(utxn->instruction[i].account_addresses_index + 1) >=
                  utxn->account_addresses_count ||
              *(utxn->instruction[i].account_addresses_index + 2) >=
                  utxn->account_addresses_count ||
              *(utxn->instruction[i].account_addresses_index + 3) >=
                  utxn->account_addresses_count)
            return SOL_V_INDEX_OUT_OF_RANGE;
          utxn->instruction[i].program.transfer_checked.source =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 0) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer_checked.token_mint =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 1) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer_checked.destination =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 2) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer_checked.owner =
              utxn->account_addresses +
              (*(utxn->instruction[i].account_addresses_index + 3) *
               SOLANA_ACCOUNT_ADDRESS_LENGTH);
          utxn->instruction[i].program.transfer_checked.amount =
              U64_READ_LE_ARRAY(utxn->instruction[i].opaque_data + 1);
          utxn->instruction[i].program.transfer_checked.decimals =
              *(utxn->instruction[i].opaque_data + sizeof(uint64_t) +
                1);    // decimal value comes after amount(which is a u64)
          break;

        default:
          break;
      }
    } else if (memcmp(
                   utxn->account_addresses +
                       utxn->instruction[i].program_id_index *
                           SOLANA_ACCOUNT_ADDRESS_LENGTH,
                   system_program_id[SOLANA_ASSOCIATED_TOKEN_PROGRAM_ID_INDEX],
                   SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      if (utxn->instruction[i].account_addresses_index_count == 0)
        return SOL_D_MIN_LENGTH;

    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_COMPUTE_BUDGET_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      if (utxn->instruction[i].opaque_data_length == 0)
        return SOL_D_MIN_LENGTH;

      compute_budget_instruction_count++;
      uint8_t instruction_enum = *(utxn->instruction[i].opaque_data);
      switch (instruction_enum) {
        case SCBI_SET_COMPUTE_UNIT_LIMIT:
          // 1-byte enum + 4-byte u32 must be present.
          if (utxn->instruction[i].opaque_data_length < 5)
            return SOL_D_READ_SIZE_MISMATCH;
          compute_unit_limit_seen = true;
          extra_data->compute_unit_limit =
              utxn->instruction[i].program.compute_unit_limit_data.units =
                  U32_READ_LE_ARRAY(utxn->instruction[i].opaque_data + 1);
          break;

        case SCBI_SET_COMPUTE_UNIT_PRICE:
          // 1-byte enum + 8-byte u64 must be present.
          if (utxn->instruction[i].opaque_data_length < 9)
            return SOL_D_READ_SIZE_MISMATCH;
          extra_data->compute_unit_price_micro_lamports =
              utxn->instruction[i]
                  .program.compute_unit_price_data.micro_lamports =
                  U64_READ_LE_ARRAY(utxn->instruction[i].opaque_data + 1);
          break;

        default:
          break;
      }
    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      // every stake instruction starts with a 4-byte tag
      if (utxn->instruction[i].opaque_data_length < 4)
        return SOL_D_MIN_LENGTH;

      extra_data->is_stake_operation = true;

      solana_instruction *ins = &utxn->instruction[i];
      // See:
      // https://docs.rs/solana-sdk/1.10.8/solana_sdk/stake/instruction/enum.StakeInstruction.html
      uint32_t instruction_enum = U32_READ_LE_ARRAY(ins->opaque_data);

      switch (instruction_enum) {
        case SPI_INITIALIZE: {
          if (extra_data->stake_initialize_instruction_index != -1)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;
          solana_stake_initialize_data *init = &ins->program.stake_initialize;
          // 0: stake account
          if (!get_instruction_account(utxn, ins, 0, &init->stake_account))
            return SOL_V_INDEX_OUT_OF_RANGE;
          // Opaque data: tag(4) + Authorized{staker:32, withdrawer:32} + Lockup
          if (ins->opaque_data_length < SOLANA_STAKE_INITIALIZE_DATA_LENGTH)
            return SOL_D_MIN_LENGTH;

          extra_data->stake_initialize_instruction_index = i;
          init->staker = ins->opaque_data + 4;
          init->withdrawer =
              ins->opaque_data + 4 + SOLANA_ACCOUNT_ADDRESS_LENGTH;
          init->lockup_unix_timestamp = U64_READ_LE_ARRAY(
              ins->opaque_data + 4 + (2 * SOLANA_ACCOUNT_ADDRESS_LENGTH));
          init->lockup_epoch = U64_READ_LE_ARRAY(
              ins->opaque_data + 4 + (2 * SOLANA_ACCOUNT_ADDRESS_LENGTH) + 8);
          break;
        }

        case SPI_DELEGATE_STAKE: {
          if (extra_data->stake_delegate_instruction_index != -1)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;
          if (ins->account_addresses_index_count < 6)
            return SOL_D_MIN_LENGTH;
          solana_stake_delegate_data *dg = &ins->program.stake_delegate;
          // 0: stake account, 1: vote account, 5: stake authority
          if (!get_instruction_account(utxn, ins, 0, &dg->stake_account) ||
              !get_instruction_account(utxn, ins, 1, &dg->vote_account) ||
              !get_instruction_account(utxn, ins, 5, &dg->authorized_account))
            return SOL_V_INDEX_OUT_OF_RANGE;

          extra_data->stake_delegate_instruction_index = i;
          break;
        }

        case SPI_SPLIT: {
          if (extra_data->split_instruction_index != -1)
            return SOL_V_UNSUPPORTED_SPLIT_COUNT;
          solana_stake_split_data *split = &ins->program.stake_split;
          // 1: destination stake account, 2: stake authority
          if (!get_instruction_account(
                  utxn, ins, 1, &split->destination_stake_account) ||
              !get_instruction_account(
                  utxn, ins, 2, &split->authorized_account))
            return SOL_V_INDEX_OUT_OF_RANGE;
          // Opaque data: tag(4) + lamports(u64)
          if (ins->opaque_data_length < 12)
            return SOL_D_MIN_LENGTH;

          extra_data->split_instruction_index = i;
          ins->parsed_kind = SOLANA_PARSED_STAKE_SPLIT;
          split->lamports = U64_READ_LE_ARRAY(ins->opaque_data + 4);
          break;
        }

        case SPI_WITHDRAW: {
          solana_stake_withdraw_data *wd = &ins->program.stake_withdraw;
          // 0: stake account, 1: recipient, 4: withdraw authority
          if (!get_instruction_account(utxn, ins, 0, &wd->stake_account) ||
              !get_instruction_account(utxn, ins, 1, &wd->recipient_account) ||
              !get_instruction_account(utxn, ins, 4, &wd->withdraw_authority))
            return SOL_V_INDEX_OUT_OF_RANGE;
          // Opaque data: tag(4) + lamports(u64)
          if (ins->opaque_data_length < 12)
            return SOL_D_MIN_LENGTH;

          extra_data->withdraw_instruction_count++;

          ins->parsed_kind = SOLANA_PARSED_STAKE_WITHDRAW;
          wd->lamports = U64_READ_LE_ARRAY(ins->opaque_data + 4);
          extra_data->total_withdraw_lamports += wd->lamports;
          break;
        }

        case SPI_DEACTIVATE: {
          solana_stake_deactivate_data *da = &ins->program.stake_deactivate;
          // 0: stake account, 2: stake authority
          if (!get_instruction_account(utxn, ins, 0, &da->stake_account) ||
              !get_instruction_account(utxn, ins, 2, &da->authorized_account))
            return SOL_V_INDEX_OUT_OF_RANGE;

          extra_data->is_deactivate_operation = true;
          extra_data->deactivate_instruction_count++;

          ins->parsed_kind = SOLANA_PARSED_STAKE_DEACTIVATE;
          break;
        }

        default:
          break;
      }
    }
  }

  // Without SetComputeUnitLimit the runtime applies a default limit per
  // instruction, so a price alone still costs a fee. Show the largest default
  // instead of 0, and cap an explicit limit the way the runtime does.
  if (!compute_unit_limit_seen) {
    uint64_t default_limit =
        (uint64_t)SOLANA_DEFAULT_INSTRUCTION_COMPUTE_UNIT_LIMIT *
        (utxn->instructions_count - compute_budget_instruction_count);
    extra_data->compute_unit_limit =
        (default_limit > SOLANA_MAX_COMPUTE_UNIT_LIMIT)
            ? SOLANA_MAX_COMPUTE_UNIT_LIMIT
            : (uint32_t)default_limit;
  } else if (extra_data->compute_unit_limit > SOLANA_MAX_COMPUTE_UNIT_LIMIT) {
    extra_data->compute_unit_limit = SOLANA_MAX_COMPUTE_UNIT_LIMIT;
  }

  // v0 txns appends an array of MessageAddressTableLookup after instructions
  // which never appears in account_addresses, and cant verifed in firmware
  if (is_versioned) {
    uint16_t lookup_count = 0;
    offset += get_compact_array_size(
        byte_array + offset,
        offset < byte_array_size ? byte_array_size - offset : 0,
        &lookup_count,
        &error);
    if (error != SOL_OK)
      return error;
    if (lookup_count != 0)
      return SOL_V_UNSUPPORTED_VERSIONED_TXN;
  }

  // every signed byte must be parsed: trailing bytes are signed but not shown
  return ((offset == byte_array_size) && (offset > 0))
             ? SOL_OK
             : SOL_D_READ_SIZE_MISMATCH;
}

int solana_validate_unsigned_txn(const solana_unsigned_txn *utxn) {
  if (utxn->instructions_count > SOLANA_MAX_INSTRUCTION_COUNT)
    return SOL_V_UNSUPPORTED_INSTRUCTION_COUNT;

  // prepare list of supported program ids and validators
  uint8_t system_program_id[SOLANA_PROGRAM_ID_COUNT]
                           [SOLANA_ACCOUNT_ADDRESS_LENGTH];
  uint8_t mainnet_validator[SOLANA_ACCOUNT_ADDRESS_LENGTH];
  uint8_t devnet_validator[SOLANA_ACCOUNT_ADDRESS_LENGTH];
  // Set System instruction address for SOL transfer
  memzero(system_program_id[SOLANA_SOL_TRANSFER_PROGRAM_ID_INDEX],
          SOLANA_ACCOUNT_ADDRESS_LENGTH);
  // Set System instruction address for Token Program
  hex_string_to_byte_array(SOLANA_TOKEN_PROGRAM_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           system_program_id[SOLANA_TOKEN_PROGRAM_ID_INDEX]);
  // Set Associated Token Program address
  hex_string_to_byte_array(
      SOLANA_ASSOCIATED_TOKEN_PROGRAM_ADDRESS,
      SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
      system_program_id[SOLANA_ASSOCIATED_TOKEN_PROGRAM_ID_INDEX]);
  // Set Compute Budget Program address
  hex_string_to_byte_array(
      SOLANA_COMPUTE_BUDGET_PROGRAM_ADDRESS,
      SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
      system_program_id[SOLANA_COMPUTE_BUDGET_PROGRAM_ID_INDEX]);
  // Set Stake Program address
  hex_string_to_byte_array(SOLANA_STAKE_PROGRAM_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX]);

  hex_string_to_byte_array(SOLANA_MAINNET_VALIDATOR_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           mainnet_validator);
  hex_string_to_byte_array(SOLANA_DEVNET_VALIDATOR_ADDRESS,
                           SOLANA_ACCOUNT_ADDRESS_LENGTH * 2,
                           devnet_validator);

  bool transfer_instruction_found = false;
  bool stake_initialize_found = false;
  int stake_initialize_index = -1;
  int create_account_with_seed_index = -1;
  int stake_delegate_index = -1;
  bool is_deactivate_operation = false;
  bool create_flow_found = false;
  int split_count = 0;
  int deactivate_instruction_count = 0;
  bool allocate_with_seed_found = false;
  const uint8_t *allocate_new_account = NULL;
  const uint8_t *transfer_recipient = NULL;
  uint64_t transfer_lamports = 0;
  const uint8_t *split_destination = NULL;
  int withdraw_instruction_count = 0;
  int compute_budget_instruction_count = 0;
  // associated token account creation: rent is paid by the user but the
  // instruction is not shown, so only the recipient's account of the token
  // being sent may be created
  int ata_instruction_count = 0;
  int ata_instruction_index = -1;
  int transfer_checked_index = -1;

  for (int i = 0; i < utxn->instructions_count; i++) {
    if (!(0 < utxn->instruction[i].program_id_index &&
          utxn->instruction[i].program_id_index <
              utxn->account_addresses_count))
      return SOL_V_INDEX_OUT_OF_RANGE;

    if (memcmp(utxn->account_addresses + utxn->instruction[i].program_id_index *
                                             SOLANA_ACCOUNT_ADDRESS_LENGTH,
               system_program_id[SOLANA_SOL_TRANSFER_PROGRAM_ID_INDEX],
               SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      uint32_t instruction_enum =
          U32_READ_LE_ARRAY(utxn->instruction[i].opaque_data);

      switch (instruction_enum) {
        case SSI_TRANSFER:    // transfer instruction
          if (transfer_instruction_found)
            return SOL_ERROR;
          transfer_instruction_found = true;
          transfer_recipient =
              utxn->instruction[i].program.transfer.recipient_account;
          transfer_lamports = utxn->instruction[i].program.transfer.lamports;
          break;

        case SSI_CREATE_ACCOUNT_WITH_SEED: {
          if (transfer_instruction_found)
            return SOL_ERROR;
          transfer_instruction_found = true;
          create_flow_found = true;
          create_account_with_seed_index = i;

          const solana_create_account_with_seed_data *cas =
              &utxn->instruction[i].program.create_account_with_seed;

          if (memcmp(cas->from_account,
                     cas->base_account,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_AUTHORITY_MISMATCH;
          if (memcmp(cas->base,
                     cas->base_account,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_AUTHORITY_MISMATCH;

          if (memcmp(cas->owner,
                     system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX],
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_PROGRAM_OWNER_MISMATCH;

          break;
        }

        case SSI_ALLOCATE_WITH_SEED: {
          if (allocate_with_seed_found)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;
          allocate_with_seed_found = true;
          is_deactivate_operation = true;
          const solana_allocate_with_seed_data *aws =
              &utxn->instruction[i].program.allocate_with_seed;
          allocate_new_account = aws->new_account;

          if (memcmp(aws->base,
                     aws->base_account,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_AUTHORITY_MISMATCH;

          if (memcmp(aws->owner,
                     system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX],
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_PROGRAM_OWNER_MISMATCH;
          break;
        }

        default:
          return SOL_V_UNSUPPORTED_INSTRUCTION;
          break;
      }
    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_TOKEN_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      uint8_t instruction_enum = *(utxn->instruction[i].opaque_data);

      switch (instruction_enum) {
        case STPI_TRANSFER_CHECKED:    // transfer checked instruction
          if (transfer_instruction_found)
            return SOL_ERROR;
          transfer_instruction_found = true;
          transfer_checked_index = i;
          break;
        default:
          return SOL_V_UNSUPPORTED_INSTRUCTION;
          break;
      }
    } else if (memcmp(
                   utxn->account_addresses +
                       utxn->instruction[i].program_id_index *
                           SOLANA_ACCOUNT_ADDRESS_LENGTH,
                   system_program_id[SOLANA_ASSOCIATED_TOKEN_PROGRAM_ID_INDEX],
                   SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      ata_instruction_count++;
      ata_instruction_index = i;

    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_COMPUTE_BUDGET_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      uint8_t instruction_enum = *(utxn->instruction[i].opaque_data);
      switch (instruction_enum) {
        case SCBI_SET_COMPUTE_UNIT_LIMIT:
        case SCBI_SET_COMPUTE_UNIT_PRICE:
          compute_budget_instruction_count++;
          break;

        default:
          return SOL_V_UNSUPPORTED_INSTRUCTION;
          break;
      }
    } else if (memcmp(utxn->account_addresses +
                          utxn->instruction[i].program_id_index *
                              SOLANA_ACCOUNT_ADDRESS_LENGTH,
                      system_program_id[SOLANA_STAKE_PROGRAM_ID_INDEX],
                      SOLANA_ACCOUNT_ADDRESS_LENGTH) == 0) {
      uint32_t instruction_enum =
          U32_READ_LE_ARRAY(utxn->instruction[i].opaque_data);

      switch (instruction_enum) {
        case SPI_INITIALIZE: {
          const solana_stake_initialize_data *init =
              &utxn->instruction[i].program.stake_initialize;
          // a lockup in force (custodian set by the host) would lock the
          // user's stake; only a lockup that has no effect is accepted
          if (init->lockup_unix_timestamp != 0 || init->lockup_epoch != 0)
            return SOL_V_STAKE_AUTHORITY_MISMATCH;
          stake_initialize_found = true;
          stake_initialize_index = i;
          create_flow_found = true;
          break;
        }

        case SPI_DELEGATE_STAKE: {
          // Must immediately follow Initialize
          if (!stake_initialize_found || stake_initialize_index != i - 1)
            return SOL_V_STAKE_SEQUENCE_MISMATCH;
          create_flow_found = true;
          stake_delegate_index = i;

          const solana_stake_delegate_data *dg =
              &utxn->instruction[i].program.stake_delegate;

          if (memcmp(dg->vote_account,
                     mainnet_validator,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0 &&
              memcmp(dg->vote_account,
                     devnet_validator,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return SOL_V_STAKE_VALIDATOR_MISMATCH;
          break;
        }

        case SPI_SPLIT: {
          // At max 1 split per txn is enough
          split_count++;
          if (split_count > 1)
            return SOL_V_UNSUPPORTED_SPLIT_COUNT;
          split_destination =
              utxn->instruction[i]
                  .program.stake_split.destination_stake_account;
          break;
        }

        case SPI_DEACTIVATE:
          is_deactivate_operation = true;
          deactivate_instruction_count++;
          break;

        case SPI_WITHDRAW:
          withdraw_instruction_count++;
          break;

        default:
          return SOL_V_UNSUPPORTED_INSTRUCTION;
          break;
      }
    } else {
      return SOL_V_UNSUPPORTED_PROGRAM;
    }
  }

  if (!transfer_instruction_found && !is_deactivate_operation &&
      withdraw_instruction_count == 0)
    return SOL_ERROR;

  if (withdraw_instruction_count > 0 &&
      (withdraw_instruction_count + compute_budget_instruction_count) !=
          utxn->instructions_count)
    return SOL_V_MIXED_STAKE_OPERATION;

  if (create_flow_found && is_deactivate_operation)
    return SOL_V_MIXED_STAKE_OPERATION;

  // Split is only expected when partially deactivating
  if (split_count > 0 && !is_deactivate_operation)
    return SOL_V_MIXED_STAKE_OPERATION;

  if (1 < ata_instruction_count)
    return SOL_V_UNSUPPORTED_INSTRUCTION;
  if (1 == ata_instruction_count) {
    // only with a token transfer, and only for its destination account of the
    // transferred mint: accounts are [payer, account, owner, mint, ...]
    const solana_instruction *ata = &utxn->instruction[ata_instruction_index];
    uint8_t *ata_account = NULL;
    uint8_t *ata_mint = NULL;
    if (-1 == transfer_checked_index ||
        !get_instruction_account(utxn, ata, 1, &ata_account) ||
        !get_instruction_account(utxn, ata, 3, &ata_mint))
      return SOL_V_UNSUPPORTED_INSTRUCTION;
    // Create (no data or 0) or CreateIdempotent (1); not RecoverNested
    if (1 < ata->opaque_data_length ||
        (1 == ata->opaque_data_length && 1 < ata->opaque_data[0]))
      return SOL_V_UNSUPPORTED_INSTRUCTION;
    const solana_token_transfer_checked_data *transfer =
        &utxn->instruction[transfer_checked_index].program.transfer_checked;
    if (memcmp(ata_account,
               transfer->destination,
               SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0 ||
        memcmp(ata_mint, transfer->token_mint, SOLANA_ACCOUNT_ADDRESS_LENGTH) !=
            0)
      return SOL_V_UNSUPPORTED_INSTRUCTION;
  }

  if (create_flow_found) {
    // CreateAccountWithSeed -> Initialize -> Delegate, all on the newly funded
    // stake account; otherwise the funded account could be left uninitialised
    // and initialised by anyone
    if (create_account_with_seed_index == -1 || stake_initialize_index == -1 ||
        stake_delegate_index == -1 ||
        create_account_with_seed_index > stake_initialize_index)
      return SOL_V_STAKE_SEQUENCE_MISMATCH;

    const uint8_t *stake_account =
        utxn->instruction[create_account_with_seed_index]
            .program.create_account_with_seed.new_account;
    if (memcmp(utxn->instruction[stake_initialize_index]
                   .program.stake_initialize.stake_account,
               stake_account,
               SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0 ||
        memcmp(utxn->instruction[stake_delegate_index]
                   .program.stake_delegate.stake_account,
               stake_account,
               SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
      return SOL_V_STAKE_AUTHORITY_MISMATCH;
  }

  if (is_deactivate_operation == true && deactivate_instruction_count == 0)
    return SOL_V_MIXED_STAKE_OPERATION;

  if (is_deactivate_operation) {
    // A Split creates a new destination account must be paired with an
    // AllocateWithSeed and Transfer, reject a bare/mismatched Transfer or a
    // Split missing its funding pair
    if ((split_count > 0) != allocate_with_seed_found)
      return SOL_V_MIXED_STAKE_OPERATION;
    if (transfer_instruction_found != allocate_with_seed_found)
      return SOL_V_MIXED_STAKE_OPERATION;
    if (allocate_with_seed_found) {
      // the funding transfer must be a System transfer: only it has a
      // recipient (a token transfer would leave it NULL and be displayed as
      // the wrong union member)
      if (NULL == transfer_recipient)
        return SOL_V_MIXED_STAKE_OPERATION;
      if (memcmp(transfer_recipient,
                 allocate_new_account,
                 SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
        return SOL_V_STAKE_AUTHORITY_MISMATCH;
      if (memcmp(split_destination,
                 allocate_new_account,
                 SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
        return SOL_V_STAKE_AUTHORITY_MISMATCH;
      // the transfer only pays the new account's rent reserve. The split
      // source is not known to be the user's, and the new account inherits
      // its authorities, so anything above the reserve could go to whoever
      // controls the source.
      if (transfer_lamports > SOLANA_STAKE_ACCOUNT_RENT_EXEMPT_RESERVE)
        return SOL_V_SPLIT_FUNDING_TOO_HIGH;
    }
  }

  return SOL_OK;
}

bool solana_verify_stake_authorities(const solana_unsigned_txn *utxn,
                                     const solana_txn_extra_data *extra_data,
                                     const uint8_t *derived_public_key) {
  if (!extra_data->is_stake_operation)
    return true;

  if (extra_data->withdraw_instruction_count > 0) {
    for (int i = 0; i < utxn->instructions_count; i++) {
      if (utxn->instruction[i].parsed_kind != SOLANA_PARSED_STAKE_WITHDRAW)
        continue;

      const solana_stake_withdraw_data *wd =
          &utxn->instruction[i].program.stake_withdraw;

      if (memcmp(wd->withdraw_authority,
                 derived_public_key,
                 SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
        return false;

      if (memcmp(wd->recipient_account,
                 derived_public_key,
                 SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
        return false;
    }
    return true;
  }

  if (extra_data->is_deactivate_operation) {
    for (int i = 0; i < utxn->instructions_count; i++) {
      switch (utxn->instruction[i].parsed_kind) {
        case SOLANA_PARSED_ALLOCATE_WITH_SEED:
          if (memcmp(
                  utxn->instruction[i].program.allocate_with_seed.base_account,
                  derived_public_key,
                  SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return false;
          break;

        case SOLANA_PARSED_STAKE_SPLIT:
          if (memcmp(
                  utxn->instruction[i].program.stake_split.authorized_account,
                  derived_public_key,
                  SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return false;
          break;

        case SOLANA_PARSED_STAKE_DEACTIVATE:
          if (memcmp(utxn->instruction[i]
                         .program.stake_deactivate.authorized_account,
                     derived_public_key,
                     SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
            return false;
          break;

        default:
          break;
      }
    }
    return true;
  }

  if (extra_data->create_account_with_seed_instruction_index < 0 ||
      extra_data->stake_initialize_instruction_index < 0 ||
      extra_data->stake_delegate_instruction_index < 0)
    return false;

  const solana_create_account_with_seed_data *cas =
      &utxn->instruction[extra_data->create_account_with_seed_instruction_index]
           .program.create_account_with_seed;
  const solana_stake_initialize_data *init =
      &utxn->instruction[extra_data->stake_initialize_instruction_index]
           .program.stake_initialize;
  const solana_stake_delegate_data *dg =
      &utxn->instruction[extra_data->stake_delegate_instruction_index]
           .program.stake_delegate;

  if (memcmp(cas->from_account,
             derived_public_key,
             SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
    return false;
  if (memcmp(init->staker, derived_public_key, SOLANA_ACCOUNT_ADDRESS_LENGTH) !=
      0)
    return false;
  if (memcmp(init->withdrawer,
             derived_public_key,
             SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
    return false;
  if (memcmp(dg->authorized_account,
             derived_public_key,
             SOLANA_ACCOUNT_ADDRESS_LENGTH) != 0)
    return false;

  return true;
}

uint8_t solana_get_decimal() {
  return SOLANA_DECIMAL;
}
