/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBCBOR_ENCODERS_H
#define LIBCBOR_ENCODERS_H

#include "cbor/common.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Is this one of the simple values 24 to 31, which are reserved by RFC 8949
 * Section 3.3 and have no well-formed encoding? */
static inline bool _cbor_is_reserved_simple_value(uint8_t value) {
  return value >= 24 && value <= 31;
}

_CBOR_NODISCARD
size_t _cbor_encode_uint8(uint8_t value, unsigned char* buffer,
                          size_t buffer_size, uint8_t offset);

_CBOR_NODISCARD
size_t _cbor_encode_uint16(uint16_t value, unsigned char* buffer,
                           size_t buffer_size, uint8_t offset);

_CBOR_NODISCARD
size_t _cbor_encode_uint32(uint32_t value, unsigned char* buffer,
                           size_t buffer_size, uint8_t offset);

_CBOR_NODISCARD
size_t _cbor_encode_uint64(uint64_t value, unsigned char* buffer,
                           size_t buffer_size, uint8_t offset);

_CBOR_NODISCARD
size_t _cbor_encode_uint(uint64_t value, unsigned char* buffer,
                         size_t buffer_size, uint8_t offset);

#ifdef __cplusplus
}
#endif

#endif  // LIBCBOR_ENCODERS_H
