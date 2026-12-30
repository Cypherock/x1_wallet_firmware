/**
 * @file pb_depth.c
 * @brief Bounded nesting-depth and strict field checks for serialized
 * protobuf messages.
 */

#include "pb_depth.h"

#include "pb_common.h"
#include "pb_decode.h"

static bool check_depth(pb_istream_t *stream,
                        const pb_msgdesc_t *fields,
                        uint8_t depth,
                        uint8_t max_depth) {
  if (depth > max_depth) {
    return false;
  }

  pb_field_iter_t iter;
  // NULL message: only the descriptor values are used
  bool has_fields = pb_field_iter_begin(&iter, fields, NULL);

  while (stream->bytes_left > 0) {
    pb_wire_type_t wire_type;
    uint32_t tag;
    bool eof;
    if (!pb_decode_tag(stream, &wire_type, &tag, &eof)) {
      return eof;
    }

    if (PB_WT_STRING == wire_type && has_fields &&
        pb_field_iter_find(&iter, tag) && PB_LTYPE_IS_SUBMSG(iter.type) &&
        NULL != iter.submsg_desc) {
      pb_istream_t substream;
      if (!pb_make_string_substream(stream, &substream)) {
        return false;
      }
      if (!check_depth(&substream, iter.submsg_desc, depth + 1, max_depth)) {
        return false;
      }
      if (!pb_close_string_substream(stream, &substream)) {
        return false;
      }
    } else if (!pb_skip_field(stream, wire_type)) {
      return false;
    }
  }

  return true;
}

bool pb_check_depth(const pb_byte_t *buf,
                    size_t size,
                    const pb_msgdesc_t *fields,
                    uint8_t max_depth) {
  if (NULL == buf || NULL == fields) {
    return false;
  }
  pb_istream_t stream = pb_istream_from_buffer(buf, size);
  return pb_check_depth_stream(&stream, fields, max_depth);
}

bool pb_check_depth_stream(pb_istream_t *stream,
                           const pb_msgdesc_t *fields,
                           uint8_t max_depth) {
  if (NULL == stream || NULL == fields) {
    return false;
  }
  return check_depth(stream, fields, 0, max_depth);
}

// at most this many distinct non-repeated fields per message level
#define PB_STRICT_MAX_FIELDS 32

static bool wire_type_matches(pb_type_t type, pb_wire_type_t wire_type) {
  // repeated scalars may be packed into one length-delimited field
  if (PB_HTYPE_REPEATED == PB_HTYPE(type) &&
      PB_LTYPE_LAST_PACKABLE >= PB_LTYPE(type) && PB_WT_STRING == wire_type) {
    return true;
  }

  switch (PB_LTYPE(type)) {
    case PB_LTYPE_BOOL:
    case PB_LTYPE_VARINT:
    case PB_LTYPE_UVARINT:
    case PB_LTYPE_SVARINT:
      return PB_WT_VARINT == wire_type;
    case PB_LTYPE_FIXED32:
      return PB_WT_32BIT == wire_type;
    case PB_LTYPE_FIXED64:
      return PB_WT_64BIT == wire_type;
    case PB_LTYPE_BYTES:
    case PB_LTYPE_STRING:
    case PB_LTYPE_SUBMESSAGE:
    case PB_LTYPE_SUBMSG_W_CB:
    case PB_LTYPE_FIXED_LENGTH_BYTES:
      return PB_WT_STRING == wire_type;
    default:
      return false;
  }
}

// reads a string field and rejects it if it holds a NUL: the decoded C string
// would end there and hide the rest from any comparison or display
static bool skip_string_without_nul(pb_istream_t *stream) {
  pb_istream_t substream;
  if (!pb_make_string_substream(stream, &substream)) {
    return false;
  }
  while (substream.bytes_left > 0) {
    pb_byte_t byte = 0;
    if (!pb_read(&substream, &byte, 1) || 0 == byte) {
      return false;
    }
  }
  return pb_close_string_substream(stream, &substream);
}

static bool check_strict(pb_istream_t *stream,
                         const pb_msgdesc_t *fields,
                         const void *layout,
                         uint8_t depth,
                         uint8_t max_depth) {
  if (depth > max_depth) {
    return false;
  }

  pb_field_iter_t iter;
  // the layout struct is only used for field addresses (members of a oneof
  // share one); it is never read or written
  if (!pb_field_iter_begin_const(&iter, fields, layout)) {
    // a message without fields must be empty
    return 0 == stream->bytes_left;
  }

  const void *seen[PB_STRICT_MAX_FIELDS] = {0};
  size_t seen_count = 0;

  while (stream->bytes_left > 0) {
    pb_wire_type_t wire_type;
    uint32_t tag;
    bool eof;
    // a zero tag is reported as eof; it is invalid here
    if (!pb_decode_tag(stream, &wire_type, &tag, &eof)) {
      return false;
    }

    if (!pb_field_iter_find(&iter, tag) || iter.tag != tag ||
        !wire_type_matches(iter.type, wire_type) ||
        PB_ATYPE_STATIC != PB_ATYPE(iter.type)) {
      return false;
    }

    if (PB_HTYPE_REPEATED != PB_HTYPE(iter.type)) {
      for (size_t i = 0; i < seen_count; i++) {
        if (seen[i] == iter.pField) {
          return false;
        }
      }
      if (PB_STRICT_MAX_FIELDS <= seen_count) {
        return false;
      }
      seen[seen_count++] = iter.pField;
    }

    if (PB_LTYPE_IS_SUBMSG(iter.type)) {
      if (NULL == iter.submsg_desc) {
        return false;
      }
      pb_istream_t substream;
      if (!pb_make_string_substream(stream, &substream)) {
        return false;
      }
      // a static submessage (or the first element of a static array) lies at
      // the field's address
      if (!check_strict(&substream,
                        iter.submsg_desc,
                        iter.pField,
                        depth + 1,
                        max_depth)) {
        return false;
      }
      if (!pb_close_string_substream(stream, &substream)) {
        return false;
      }
    } else if (PB_LTYPE_STRING == PB_LTYPE(iter.type)) {
      if (!skip_string_without_nul(stream)) {
        return false;
      }
    } else if (!pb_skip_field(stream, wire_type)) {
      return false;
    }
  }

  return true;
}

bool pb_check_strict(const pb_byte_t *buf,
                     size_t size,
                     const pb_msgdesc_t *fields,
                     const void *layout,
                     uint8_t max_depth) {
  if (NULL == buf || NULL == fields || NULL == layout) {
    return false;
  }
  pb_istream_t stream = pb_istream_from_buffer(buf, size);
  return check_strict(&stream, fields, layout, 0, max_depth);
}
