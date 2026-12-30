/**
 * @file    canton_api.c
 * @author  Cypherock X1 Team
 * @brief   Defines helpers apis for canton internal usage
 *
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

#include "canton_api.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "assert_conf.h"
#include "canton/core.pb.h"
#include "common_error.h"
#include "core_api.h"
#include "error.pb.h"
#include "events.h"
#include "memzero.h"
#include "p0_events.h"
#include "pb.h"
#include "pb_decode.h"
#include "pb_depth.h"
#include "pb_encode.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

/// Max protobuf nesting accepted for serialized canton data (about 20 levels
/// of DAML values; each level is Value -> Record -> RecordField)
#define CANTON_PB_MAX_DEPTH 64

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/// Read position of a stream over chunked data
typedef struct {
  canton_chunked_data_t *data;
  canton_data_chunk_t *chunk;
  size_t offset;
  /// release each chunk once it is read
  bool release;
} canton_chunked_reader_t;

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

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

canton_result_t init_canton_result(pb_size_t result_tag) {
  canton_result_t result = CANTON_RESULT_INIT_ZERO;
  result.which_response = result_tag;
  return result;
}

bool check_canton_query(const canton_query_t *query, pb_size_t exp_query_tag) {
  if ((NULL == query) || (exp_query_tag != query->which_request)) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_INVALID_QUERY);
    return false;
  }
  return true;
}

bool decode_canton_query(const uint8_t *data,
                         uint16_t data_size,
                         canton_query_t *query_out) {
  if (NULL == data || 0 == data_size || NULL == query_out) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
    return false;
  }

  /* zero query_out for safety */
  memzero(query_out, sizeof(canton_query_t));

  /* create pb stream for reading */
  pb_istream_t stream = pb_istream_from_buffer(data, data_size);

  /* decode stream */
  bool status = pb_decode(&stream, CANTON_QUERY_FIELDS, query_out);

  /* send error to host incase failed to decode */
  if (false == status) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
  }

  return status;
}

bool encode_canton_result(const canton_result_t *result,
                          uint8_t *buffer,
                          uint16_t max_buffer_len,
                          size_t *bytes_written_out) {
  if (NULL == result || NULL == buffer || NULL == bytes_written_out ||
      0 >= max_buffer_len) {
    return false;
  }

  /* create a stream to write to the buffer */
  pb_ostream_t stream = pb_ostream_from_buffer(buffer, max_buffer_len);

  /* encode the message */
  bool status = pb_encode(&stream, CANTON_RESULT_FIELDS, result);

  if (true == status) {
    *bytes_written_out = stream.bytes_written;
  }

  return status;
}

void canton_send_error(pb_size_t which_error, uint32_t error_code) {
  canton_result_t result = init_canton_result(CANTON_RESULT_COMMON_ERROR_TAG);
  result.common_error = init_common_error(which_error, error_code);
  canton_send_result(&result);
}

void canton_send_result(const canton_result_t *result) {
  uint8_t buffer[1700] = {0};
  size_t bytes_encoded = 0;
  ASSERT(encode_canton_result(result, buffer, sizeof(buffer), &bytes_encoded));
  send_response_to_host(buffer, bytes_encoded);
}

bool canton_get_query(canton_query_t *query, pb_size_t exp_query_tag) {
  evt_status_t event = get_events(EVENT_CONFIG_USB, MAX_INACTIVITY_TIMEOUT);

  return true != event.p0_event.flag &&
         decode_canton_query(
             event.usb_event.p_msg, event.usb_event.msg_size, query) &&
         check_canton_query(query, exp_query_tag);
}

bool decode_canton_serialized_data(const uint8_t *data,
                                   size_t data_size,
                                   const pb_msgdesc_t *fields,
                                   void *dest_struct,
                                   size_t dest_size) {
  if (NULL == data || 0 == data_size || NULL == fields || NULL == dest_struct) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
    return false;
  }

  /* zero dest_struct for safety (the whole struct, not just a pointer) */
  memzero(dest_struct, dest_size);

  /* DAML values nest recursively; pb_decode has no depth limit */
  if (!pb_check_depth(data, data_size, fields, CANTON_PB_MAX_DEPTH)) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
    return false;
  }

  /* create pb stream for reading */
  pb_istream_t stream = pb_istream_from_buffer(data, data_size);

  /* decode stream */
  bool status = pb_decode(&stream, fields, dest_struct);

  /* send error to host incase failed to decode */
  if (false == status) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
  }

  return status;
}

static bool read_chunked_data(pb_istream_t *stream,
                              pb_byte_t *buf,
                              size_t count) {
  canton_chunked_reader_t *reader = (canton_chunked_reader_t *)stream->state;

  while (0 < count) {
    canton_data_chunk_t *chunk = reader->chunk;
    if (NULL == chunk) {
      return false;
    }

    size_t size = chunk->size - reader->offset;
    if (size > count) {
      size = count;
    }
    memcpy(buf, chunk->bytes + reader->offset, size);
    buf += size;
    count -= size;
    reader->offset += size;

    if (reader->offset == chunk->size) {
      reader->chunk = chunk->next;
      reader->offset = 0;
      if (reader->release) {
        reader->data->head = chunk->next;
        free(chunk);
      }
    }
  }

  return true;
}

static pb_istream_t get_chunked_data_stream(canton_chunked_reader_t *reader,
                                            canton_chunked_data_t *data,
                                            bool release) {
  reader->data = data;
  reader->chunk = data->head;
  reader->offset = 0;
  reader->release = release;

  pb_istream_t stream = {0};
  stream.callback = read_chunked_data;
  stream.state = reader;
  stream.bytes_left = data->size;
  return stream;
}

bool canton_chunked_data_append(canton_chunked_data_t *data,
                                const uint8_t *bytes,
                                size_t size) {
  if (0 == size) {
    return true;
  }

  canton_data_chunk_t *chunk =
      (canton_data_chunk_t *)malloc(sizeof(canton_data_chunk_t) + size);
  if (NULL == chunk) {
    return false;
  }
  chunk->next = NULL;
  chunk->size = size;
  memcpy(chunk->bytes, bytes, size);

  if (NULL == data->head) {
    data->head = chunk;
  } else {
    data->tail->next = chunk;
  }
  data->tail = chunk;
  data->size += size;
  return true;
}

void canton_chunked_data_release(canton_chunked_data_t *data) {
  while (NULL != data->head) {
    canton_data_chunk_t *next = data->head->next;
    free(data->head);
    data->head = next;
  }
  data->tail = NULL;
  data->size = 0;
}

bool decode_canton_chunked_data(canton_chunked_data_t *data,
                                const pb_msgdesc_t *fields,
                                void *dest_struct,
                                size_t dest_size) {
  if (NULL == data) {
    return false;
  }

  bool status = false;
  if (0 < data->size && NULL != fields && NULL != dest_struct) {
    memzero(dest_struct, dest_size);

    canton_chunked_reader_t reader = {0};
    pb_istream_t stream = get_chunked_data_stream(&reader, data, false);
    /* DAML values nest recursively; pb_decode has no depth limit */
    if (pb_check_depth_stream(&stream, fields, CANTON_PB_MAX_DEPTH)) {
      stream = get_chunked_data_stream(&reader, data, true);
      status = pb_decode(&stream, fields, dest_struct);
    }
  }

  canton_chunked_data_release(data);

  if (!status) {
    canton_send_error(ERROR_COMMON_ERROR_CORRUPT_DATA_TAG,
                      ERROR_DATA_FLOW_DECODING_FAILED);
  }
  return status;
}
