/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBCBOR_ENCODING_H
#define LIBCBOR_ENCODING_H

#include "cbor/cbor_export.h"
#include "cbor/common.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * All cbor_encode_* methods take 2 or 3 arguments:
 * - a logical `value` to encode (except for trivial items such as NULLs)
 * - an output `buffer` pointer
 * - a `buffer_size` specification
 *
 * They serialize the `value` into one or more bytes and write the bytes to the
 * output `buffer` and return either the number of bytes written, or 0 if the
 * `buffer_size` was too small to fit the serialized value (in which case it is
 * not modified).
 *
 * cbor_encode_ctrl also returns 0 for values that cannot be encoded, regardless
 * of the `buffer_size`.
 */

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_uint8(uint8_t, unsigned char*,
                                                     size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_uint16(uint16_t, unsigned char*,
                                                      size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_uint32(uint32_t, unsigned char*,
                                                      size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_uint64(uint64_t, unsigned char*,
                                                      size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_uint(uint64_t, unsigned char*,
                                                    size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_negint8(uint8_t, unsigned char*,
                                                       size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_negint16(uint16_t,
                                                        unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_negint32(uint32_t,
                                                        unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_negint64(uint64_t,
                                                        unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_negint(uint64_t, unsigned char*,
                                                      size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_bytestring_start(size_t,
                                                                unsigned char*,
                                                                size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t
cbor_encode_indef_bytestring_start(unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_string_start(size_t,
                                                            unsigned char*,
                                                            size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t
cbor_encode_indef_string_start(unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_array_start(size_t,
                                                           unsigned char*,
                                                           size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_indef_array_start(unsigned char*,
                                                                 size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_map_start(size_t, unsigned char*,
                                                         size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_indef_map_start(unsigned char*,
                                                               size_t);

/** Encodes a tag header (see the `CBOR_TAG_*` constants in `cbor/tags.h`, e.g.
 * #CBOR_TAG_DATETIME_STRING, for RFC 8949 tags) */
_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_tag(uint64_t, unsigned char*,
                                                   size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_bool(bool, unsigned char*,
                                                    size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_null(unsigned char*, size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_undef(unsigned char*, size_t);

/** Encodes a half-precision float
 *
 * Since there is no native representation or semantics for half floats
 * in the language, we use single-precision floats, as every value that
 * can be expressed as a half-float can also be expressed as a float.
 *
 * This however means that not all floats passed to this function can be
 * unambiguously encoded. The behavior is as follows:
 *  - Infinity, NaN are preserved
 *  - Zero is preserved
 *  - Denormalized (subnormal) single-precision numbers are far below the
 *    smallest half-precision subnormal and encode as zero with the sign bit
 *    preserved
 *  - All other numbers
 *   - If the logical value of the exponent is < -25 (i.e. the magnitude is
 *     below 2^-25, half the smallest half-precision subnormal), the output is
 *     zero with the sign bit preserved
 *   - If the logical value of the exponent is between -25 and -15, the output
 *     is a half-precision subnormal: the magnitude is rounded to a multiple
 *     of 2^-24, with ties rounded away from zero. Values in [2^-25, 2^-24)
 *     round up to 2^-24, and values just below 2^-14 may round up to the
 *     smallest normal half-float, 2^-14
 *   - If the logical value of the exponent is > 15 (i.e. the magnitude is
 *     >= 65536, beyond the largest finite half-float 65504), the output is
 *     infinity with the sign bit preserved
 *   - In all other cases, the sign bit, the exponent, and 10 most significant
 *     bits of the significand are kept (the remaining bits are truncated, not
 *     rounded)
 *
 * Note: NaN sign and the top 10 bits of the payload are preserved. Signaling
 * NaN payloads are preserved on a best-effort basis: some CPUs quiet them
 * when the value passes through a floating point register.
 */
_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_half(float, unsigned char*,
                                                    size_t);
/** Encodes a single precision float
 *
 * The IEEE 754 bit pattern is preserved, including the sign and payload of
 * NaNs. Signaling NaN payloads are preserved on a best-effort basis: some
 * CPUs quiet them when the value passes through a floating point register.
 */
_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_single(float, unsigned char*,
                                                      size_t);

/** Encodes a double precision float
 *
 * The IEEE 754 bit pattern is preserved, including the sign and payload of
 * NaNs. Signaling NaN payloads are preserved on a best-effort basis: some
 * CPUs quiet them when the value passes through a floating point register.
 */
_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_double(double, unsigned char*,
                                                      size_t);

_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_break(unsigned char*, size_t);

/** Encodes a simple value
 *
 * Simple values 24 to 31 are reserved by [RFC 8949 Section
 * 3.3](https://www.rfc-editor.org/rfc/rfc8949#section-3.3) and have no
 * well-formed encoding. Nothing is written for them and the result is 0 even
 * when the buffer is large enough, so clients that retry with a larger buffer
 * must check for them first.
 *
 * @param value The simple value to encode
 * @param[out] buffer Buffer to encode to
 * @param buffer_size Size of the \p buffer
 * @return Number of bytes written
 * @return 0 if the \p buffer_size doesn't fit the result, or if \p value is
 * reserved
 */
_CBOR_NODISCARD CBOR_EXPORT size_t cbor_encode_ctrl(uint8_t value,
                                                    unsigned char* buffer,
                                                    size_t buffer_size);

#ifdef __cplusplus
}
#endif

#endif  // LIBCBOR_ENCODING_H
