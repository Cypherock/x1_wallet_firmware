/**
 * @file pb_depth.h
 * @brief Bounded nesting-depth check for serialized protobuf messages.
 *
 * nanopb decodes nested submessages recursively and has no depth limit, so a
 * deeply nested recursive message (e.g. a value containing a value) can
 * exhaust the stack while it is being decoded. The check below walks the wire
 * format with the message descriptors, recursing only up to a fixed bound, so
 * that such input can be rejected before calling pb_decode.
 */

#ifndef PB_DEPTH_H
#define PB_DEPTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pb.h"
#include "pb_decode.h"

/**
 * @brief Checks that a serialized message does not nest submessages deeper
 * than max_depth.
 *
 * The top level message is depth 0. Only fields that the descriptors declare
 * as submessages are descended into; every other field is skipped.
 *
 * @param buf Serialized message
 * @param size Size of buf
 * @param fields Descriptor of the top level message
 * @param max_depth Maximum allowed nesting depth
 *
 * @return true if the message is well formed (at the wire level) and within
 * max_depth, false otherwise
 */
bool pb_check_depth(const pb_byte_t *buf,
                    size_t size,
                    const pb_msgdesc_t *fields,
                    uint8_t max_depth);

/**
 * @brief Same as pb_check_depth, for a message that is read from a stream.
 *
 * @param stream Stream holding exactly the serialized message; it is consumed
 * @param fields Descriptor of the top level message
 * @param max_depth Maximum allowed nesting depth
 *
 * @return true if the message is well formed (at the wire level) and within
 * max_depth, false otherwise
 */
bool pb_check_depth_stream(pb_istream_t *stream,
                           const pb_msgdesc_t *fields,
                           uint8_t max_depth);

/**
 * @brief Checks that a serialized message holds only fields its descriptors
 * declare, each with the expected wire type, and that no non-repeated field
 * (or more than one member of a oneof) appears twice.
 *
 * pb_decode skips unknown fields and keeps the last of repeated singular
 * fields. When the received bytes themselves are hashed and signed, such
 * fields would be signed without being checked, while the receiver may
 * interpret them. Zero tags, trailing garbage and strings holding a NUL are
 * rejected as well.
 *
 * @param buf Serialized message
 * @param size Size of buf
 * @param fields Descriptor of the top level message
 * @param layout A zeroed instance of the top level message struct, used only
 * to tell fields (and oneof members) apart by their address
 * @param max_depth Maximum allowed nesting depth
 *
 * @return true if every field is known and unique, false otherwise
 */
bool pb_check_strict(const pb_byte_t *buf,
                     size_t size,
                     const pb_msgdesc_t *fields,
                     const void *layout,
                     uint8_t max_depth);

#endif /* PB_DEPTH_H */
