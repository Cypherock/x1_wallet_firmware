/**
 * @file    unit_tests_lists.c
 * @author  Cypherock X1 Team
 * @brief   MMain file to handle execution of all unit tests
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

#include "p0_events_test.h"
#include "ui_events_test.h"
#include "unity_fixture.h"

TEST_GROUP_RUNNER(event_getter_test) {
  RUN_TEST_CASE(event_getter_test, no_event);
  RUN_TEST_CASE(event_getter_test, p0_event);
  RUN_TEST_CASE(event_getter_test, ui_event);
  RUN_TEST_CASE(event_getter_test, usb_event);
  RUN_TEST_CASE(event_getter_test, listening_all_events);
  RUN_TEST_CASE(event_getter_test, listening_all_available_one);
  RUN_TEST_CASE(event_getter_test, disabled_events);
}

TEST_GROUP_RUNNER(xpub) {
  RUN_TEST_CASE(xpub, derivation_path_tests);
}

TEST_GROUP_RUNNER(p0_events_test) {
  RUN_TEST_CASE(p0_events_test, inactivity_evt);
  RUN_TEST_CASE(p0_events_test, abort_evt);
  RUN_TEST_CASE(p0_events_test, abort_inactivity_race);
  RUN_TEST_CASE(p0_events_test, inactivity_refresh_on_joystick_movement);
}

TEST_GROUP_RUNNER(usb_evt_api_test) {
  RUN_TEST_CASE(usb_evt_api_test, basic);
  RUN_TEST_CASE(usb_evt_api_test, consume_and_free)
  RUN_TEST_CASE(usb_evt_api_test, consume_and_respond)
  RUN_TEST_CASE(usb_evt_api_test, stitch_data_chunks)
  RUN_TEST_CASE(usb_evt_api_test, send_data_chunks)
}

TEST_GROUP_RUNNER(ui_events_test) {
  RUN_TEST_CASE(ui_events_test, set_confirm);
  RUN_TEST_CASE(ui_events_test, set_cancel);
  RUN_TEST_CASE(ui_events_test, set_list);
  RUN_TEST_CASE(ui_events_test, set_text_input);
  RUN_TEST_CASE(ui_events_test, event_getter);
  RUN_TEST_CASE(ui_events_test, fill_input_test);
  RUN_TEST_CASE(ui_events_test, input_event_null_ptr);
  RUN_TEST_CASE(ui_events_test, ui_get_event_null_ptr);
}

TEST_GROUP_RUNNER(nfc_events_test) {
  RUN_TEST_CASE(nfc_events_test, set_card_detect_event);
  RUN_TEST_CASE(nfc_events_test, set_card_removed_event);
}

TEST_GROUP_RUNNER(core_session_test) {
  RUN_TEST_CASE(core_session_test, core_session_initate_ok);
  RUN_TEST_CASE(core_session_test, core_session_start_fail);
  RUN_TEST_CASE(core_session_test,
                core_session_aes_encrypt_session_state_terminated);
  RUN_TEST_CASE(core_session_test,
                core_session_aes_decrypt_session_state_terminated);
  RUN_TEST_CASE(core_session_test, core_session_wallet_id_check_fail);
  RUN_TEST_CASE(core_session_test, core_session_all_ok);
}

#ifdef NFC_EVENT_CARD_DETECT_MANUAL_TEST
TEST_GROUP_RUNNER(nfc_events_manual_test) {
  RUN_TEST_CASE(nfc_events_manual_test, detect_and_remove_card);
}
#endif

TEST_GROUP_RUNNER(array_lists_tests) {
  RUN_TEST_CASE(array_list_tests, insert_multiple);
  RUN_TEST_CASE(array_list_tests, insert_in_full_array);
  RUN_TEST_CASE(array_list_tests, insert_NULL);
  RUN_TEST_CASE(array_list_tests, delete_single_element);
  RUN_TEST_CASE(array_list_tests, delete_first_element);
  RUN_TEST_CASE(array_list_tests, delete_last_element);
  RUN_TEST_CASE(array_list_tests, delete_middle_element);
  RUN_TEST_CASE(array_list_tests, delete_element_when_list_empty);
}

TEST_GROUP_RUNNER(flow_engine_tests) {
  RUN_TEST_CASE(flow_engine_tests, engine_use_case_test);
}

TEST_GROUP_RUNNER(manager_api_test) {
  RUN_TEST_CASE(manager_api_test, decode_valid_manager_bs);
  RUN_TEST_CASE(manager_api_test, decode_invalid_manager_bs_incorrect_size);
  RUN_TEST_CASE(manager_api_test, encode_valid_manager_result);
  RUN_TEST_CASE(manager_api_test, encode_invalid_size_manager_result);
}

TEST_GROUP_RUNNER(btc_txn_helper_test) {
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_transaction_weight_legacy1);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_transaction_weight_legacy2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_transaction_weight_segwit1);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_transaction_weight_segwit2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_transaction_weight_mixed);

  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_format_value_0sat);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_format_value_1sat);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_format_value_1001sat);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_format_value_1btc);

  RUN_TEST_CASE(btc_txn_helper_test, btc_script_check_script_address);
  RUN_TEST_CASE(btc_txn_helper_test,
                btc_script_check_p2sh_p2pwkh_script_address);

  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_p2pkh_digest_1_2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_p2wpkh_digest_1_2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_p2wpkh_digest_2_2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_p2wpkh_in_p2sh_digest_1_2);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_p2wpkh_in_p2sh_digest_2_2);

  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_get_fee);
  RUN_TEST_CASE(btc_txn_helper_test, btc_txn_helper_get_fee_overspend);
}

TEST_GROUP_RUNNER(btc_helper_test) {
  RUN_TEST_CASE(btc_helper_test, btc_helper_get_segwit_addr_even_y);
  RUN_TEST_CASE(btc_helper_test, btc_helper_get_segwit_addr_odd_y);

  RUN_TEST_CASE(btc_helper_test, btc_helper_generate_xpub_nsegwit);
  RUN_TEST_CASE(btc_helper_test, btc_helper_generate_xpub_segwit);
  RUN_TEST_CASE(btc_helper_test, btc_helper_generate_xpub_legacy);
}

TEST_GROUP_RUNNER(btc_script_test) {
  RUN_TEST_CASE(btc_script_test, btc_script_ltc_nsegwit_address);
  RUN_TEST_CASE(btc_script_test, btc_script_ltc_legacy_address);
  RUN_TEST_CASE(btc_script_test, btc_script_ltc_p2sh_address1);
  RUN_TEST_CASE(btc_script_test, btc_script_p2wsh_address);
  RUN_TEST_CASE(btc_script_test, btc_script_p2wsh_trailing_bytes);
}

TEST_GROUP_RUNNER(evm_txn_test) {
  RUN_TEST_CASE(evm_txn_test, evm_txn_eth_transfer);
  RUN_TEST_CASE(evm_txn_test, evm_txn_usdt_transfer);
  RUN_TEST_CASE(evm_txn_test, evm_txn_haka_transfer);
  RUN_TEST_CASE(evm_txn_test, evm_txn_blind_signing);
  RUN_TEST_CASE(evm_txn_test, evm_txn_token_deposit);
}

TEST_GROUP_RUNNER(evm_eip1559_tests) {
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_1_acl1);
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_1_acl2);
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_1_acl3);
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_2_acl1);
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_2_acl2);
  RUN_TEST_CASE(evm_eip1559_tests, evm_version_2_acl3);
}

TEST_GROUP_RUNNER(evm_sign_msg_test) {
  RUN_TEST_CASE(evm_sign_msg_test, evm_sign_msg_test_empty_typed_data_hash);
  RUN_TEST_CASE(evm_sign_msg_test,
                evm_sign_msg_test_domain_only_typed_data_hash);
  RUN_TEST_CASE(evm_sign_msg_test, evm_sign_msg_test_typed_data_hash);
  RUN_TEST_CASE(evm_sign_msg_test, evm_sign_msg_test_personal_sign_hash);
  RUN_TEST_CASE(evm_sign_msg_test, evm_sign_msg_test_eth_sign_hash);
}

TEST_GROUP_RUNNER(near_helper_test) {
  RUN_TEST_CASE(near_helper_test, near_helper_send_decoder_transfer_action);
  RUN_TEST_CASE(near_helper_test,
                near_helper_send_decoder_transfer_action_to_explicit_account);
  RUN_TEST_CASE(near_helper_test,
                near_helper_send_decoder_function_call_explicit_account);
  RUN_TEST_CASE(near_helper_test, near_helper_sign_txn);
}

TEST_GROUP_RUNNER(near_txn_user_verification_test) {
  RUN_TEST_CASE(near_txn_user_verification_test,
                near_txn_user_verification_transfer_action);
  RUN_TEST_CASE(near_txn_user_verification_test,
                near_txn_user_verification_transfer_action_to_explicit_account);
  RUN_TEST_CASE(near_txn_user_verification_test,
                near_txn_user_verification_function_call_explicit_account);
}

TEST_GROUP_RUNNER(solana_add_account_test) {
  RUN_TEST_CASE(solana_add_account_test, solana_validate_req_action);
  RUN_TEST_CASE(solana_add_account_test, solana_get_addr_action);
}

TEST_GROUP_RUNNER(inheritance_encryption_tests) {
  RUN_TEST_CASE(inheritance_encryption_tests, encryption_invalid_request);
  RUN_TEST_CASE(inheritance_encryption_tests, encryption_invalid_wallet_id);
  RUN_TEST_CASE(inheritance_encryption_tests, encryption_wallet_pin_not_set);
}
TEST_GROUP_RUNNER(inheritance_auth_wallet_tests) {
  RUN_TEST_CASE(inheritance_auth_wallet_tests, auth_wallet_valid_input_fail);
  RUN_TEST_CASE(inheritance_auth_wallet_tests, auth_wallet_which_request_fail);
  RUN_TEST_CASE(inheritance_auth_wallet_tests,
                auth_wallet_valid_wallet_id_fail);
  RUN_TEST_CASE(inheritance_auth_wallet_tests,
                auth_wallet_min_challenge_length_fail);
  RUN_TEST_CASE(inheritance_auth_wallet_tests,
                auth_wallet_max_challenge_length_fail);
  RUN_TEST_CASE(inheritance_auth_wallet_tests, auth_wallet_ok);
}

TEST_GROUP_RUNNER(inheritance_decryption_tests) {
  RUN_TEST_CASE(inheritance_decryption_tests, decryption_invalid_request);
  // RUN_TEST_CASE(inheritance_decryption_tests, decryption_invalid_wallet_id);
}

TEST_GROUP_RUNNER(utils_tests) {
  RUN_TEST_CASE(utils_tests, der_to_sig_1);
  RUN_TEST_CASE(utils_tests, der_to_sig_2);
  RUN_TEST_CASE(utils_tests, der_to_sig_oversized_integer);
  RUN_TEST_CASE(utils_tests, der_to_sig_33_byte_integer_without_padding);
  RUN_TEST_CASE(utils_tests, der_to_sig_truncated_input);
  RUN_TEST_CASE(utils_tests, escape_string_non_print_utf);
  RUN_TEST_CASE(utils_tests, escape_string_symbol);
  RUN_TEST_CASE(utils_tests, escape_string_ascii);
  RUN_TEST_CASE(utils_tests, escape_string_invalid_non_print_utf);
  RUN_TEST_CASE(utils_tests, escape_string_short_out_buff);
  RUN_TEST_CASE(utils_tests, escape_string_invalid_args);
}

TEST_GROUP_RUNNER(byte_stream_tests) {
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_null_stream);
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_null_destination);
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_null_stream_pointer);
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_null_writer_callback);
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_negative_offset);
  RUN_TEST_CASE(byte_stream_tests,
                returns_error_for_offset_greater_than_capacity);
  RUN_TEST_CASE(byte_stream_tests, returns_error_when_writer_fails);
  RUN_TEST_CASE(byte_stream_tests, returns_error_for_zero_capacity);
  RUN_TEST_CASE(byte_stream_tests,
                can_handle_large_reads_with_multiple_writer_calls);
  RUN_TEST_CASE(byte_stream_tests, can_handle_small_chunk_reads);
  RUN_TEST_CASE(byte_stream_tests, skip_handles_large_offsets);
  RUN_TEST_CASE(byte_stream_tests, handles_writer_changing_stream_parameters);
  RUN_TEST_CASE(byte_stream_tests, read_exactly_capacity_size);
}

TEST_GROUP_RUNNER(btc_inputs_validator_tests) {
  RUN_TEST_CASE(btc_inputs_validator_tests, test_null_stream);
  RUN_TEST_CASE(btc_inputs_validator_tests, test_null_input);
  RUN_TEST_CASE(btc_inputs_validator_tests, btc_txn_helper_verify_input_p2pk);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_txn_helper_verify_input_p2pk_fail);
  RUN_TEST_CASE(btc_inputs_validator_tests, btc_txn_helper_verify_input_p2pkh);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_txn_helper_verify_input_p2pkh_fail);
  RUN_TEST_CASE(btc_inputs_validator_tests, btc_txn_helper_verify_input_p2wpkh);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_txn_helper_verify_input_p2wpkh_fail);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_txn_helper_verify_input_p2wpkh_in_p2sh);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_txn_helper_verify_input_p2wpkh_in_p2sh_fail);
  RUN_TEST_CASE(btc_inputs_validator_tests,
                btc_validate_inputs_for_a_transaction_with_witness_data);
}

TEST_GROUP_RUNNER(zcash_txn_helper_test) {
  RUN_TEST_CASE(zcash_txn_helper_test, zcash_txn_helper_v5_digest);
  RUN_TEST_CASE(zcash_txn_helper_test, zcash_txn_helper_v6_digest);
  RUN_TEST_CASE(zcash_txn_helper_test, zcash_txn_helper_ironwood_size_mismatch);
  RUN_TEST_CASE(zcash_txn_helper_test, zcash_script_p2pkh_mainnet_address);
}

TEST_GROUP_RUNNER(zcash_note_test) {
  RUN_TEST_CASE(zcash_note_test, zcash_note_ua_orchard_receiver);
  RUN_TEST_CASE(zcash_note_test, zcash_note_ua_invalid);
  RUN_TEST_CASE(zcash_note_test, zcash_note_diversify_hash);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_valid);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_wrong_value);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_wrong_rseed);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_other_receiver);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_tampered_action);
  RUN_TEST_CASE(zcash_note_test, zcash_note_verify_missing_input);
  RUN_TEST_CASE(zcash_note_test, zcash_note_point_from_bytes_invalid);
  RUN_TEST_CASE(zcash_note_test, zcash_note_incomplete_add_exceptional);
}

TEST_GROUP_RUNNER(zcash_private_send_test) {
  RUN_TEST_CASE(zcash_private_send_test,
                zcash_private_send_transparent_deposit);
  RUN_TEST_CASE(zcash_private_send_test, zcash_private_send_ironwood_deposit);
  RUN_TEST_CASE(zcash_private_send_test,
                zcash_private_send_other_address_rejected);
  RUN_TEST_CASE(zcash_private_send_test,
                zcash_private_send_signature_single_use);
  RUN_TEST_CASE(zcash_private_send_test,
                zcash_private_send_other_wallet_rejected);
}
