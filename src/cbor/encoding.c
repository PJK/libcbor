/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "encoding.h"

#include <math.h>

#include "internal/encoders.h"

size_t cbor_encode_uint8(uint8_t value, unsigned char* buffer,
                         size_t buffer_size) {
  return _cbor_encode_uint8(value, buffer, buffer_size, 0x00);
}

size_t cbor_encode_uint16(uint16_t value, unsigned char* buffer,
                          size_t buffer_size) {
  return _cbor_encode_uint16(value, buffer, buffer_size, 0x00);
}

size_t cbor_encode_uint32(uint32_t value, unsigned char* buffer,
                          size_t buffer_size) {
  return _cbor_encode_uint32(value, buffer, buffer_size, 0x00);
}

size_t cbor_encode_uint64(uint64_t value, unsigned char* buffer,
                          size_t buffer_size) {
  return _cbor_encode_uint64(value, buffer, buffer_size, 0x00);
}

size_t cbor_encode_uint(uint64_t value, unsigned char* buffer,
                        size_t buffer_size) {
  return _cbor_encode_uint(value, buffer, buffer_size, 0x00);
}

size_t cbor_encode_negint8(uint8_t value, unsigned char* buffer,
                           size_t buffer_size) {
  return _cbor_encode_uint8(value, buffer, buffer_size, 0x20);
}

size_t cbor_encode_negint16(uint16_t value, unsigned char* buffer,
                            size_t buffer_size) {
  return _cbor_encode_uint16(value, buffer, buffer_size, 0x20);
}

size_t cbor_encode_negint32(uint32_t value, unsigned char* buffer,
                            size_t buffer_size) {
  return _cbor_encode_uint32(value, buffer, buffer_size, 0x20);
}

size_t cbor_encode_negint64(uint64_t value, unsigned char* buffer,
                            size_t buffer_size) {
  return _cbor_encode_uint64(value, buffer, buffer_size, 0x20);
}

size_t cbor_encode_negint(uint64_t value, unsigned char* buffer,
                          size_t buffer_size) {
  return _cbor_encode_uint(value, buffer, buffer_size, 0x20);
}

size_t cbor_encode_bytestring_start(size_t length, unsigned char* buffer,
                                    size_t buffer_size) {
  return _cbor_encode_uint((size_t)length, buffer, buffer_size, 0x40);
}

size_t _cbor_encode_byte(uint8_t value, unsigned char* buffer,
                         size_t buffer_size) {
  if (buffer_size >= 1) {
    buffer[0] = value;
    return 1;
  } else {
    return 0;
  }
}

size_t cbor_encode_indef_bytestring_start(unsigned char* buffer,
                                          size_t buffer_size) {
  return _cbor_encode_byte(0x5F, buffer, buffer_size);
}

size_t cbor_encode_string_start(size_t length, unsigned char* buffer,
                                size_t buffer_size) {
  return _cbor_encode_uint((size_t)length, buffer, buffer_size, 0x60);
}

size_t cbor_encode_indef_string_start(unsigned char* buffer,
                                      size_t buffer_size) {
  return _cbor_encode_byte(0x7F, buffer, buffer_size);
}

size_t cbor_encode_array_start(size_t length, unsigned char* buffer,
                               size_t buffer_size) {
  return _cbor_encode_uint((size_t)length, buffer, buffer_size, 0x80);
}

size_t cbor_encode_indef_array_start(unsigned char* buffer,
                                     size_t buffer_size) {
  return _cbor_encode_byte(0x9F, buffer, buffer_size);
}

size_t cbor_encode_map_start(size_t length, unsigned char* buffer,
                             size_t buffer_size) {
  return _cbor_encode_uint((size_t)length, buffer, buffer_size, 0xA0);
}

size_t cbor_encode_indef_map_start(unsigned char* buffer, size_t buffer_size) {
  return _cbor_encode_byte(0xBF, buffer, buffer_size);
}

size_t cbor_encode_tag(uint64_t value, unsigned char* buffer,
                       size_t buffer_size) {
  return _cbor_encode_uint(value, buffer, buffer_size, 0xC0);
}

size_t cbor_encode_bool(bool value, unsigned char* buffer, size_t buffer_size) {
  return value ? _cbor_encode_byte(0xF5, buffer, buffer_size)
               : _cbor_encode_byte(0xF4, buffer, buffer_size);
}

size_t cbor_encode_null(unsigned char* buffer, size_t buffer_size) {
  return _cbor_encode_byte(0xF6, buffer, buffer_size);
}

size_t cbor_encode_undef(unsigned char* buffer, size_t buffer_size) {
  return _cbor_encode_byte(0xF7, buffer, buffer_size);
}

size_t cbor_encode_half(float value, unsigned char* buffer,
                        size_t buffer_size) {
  // TODO: Broken on systems that do not use IEEE 754
  /* Assuming value is normalized */
  uint32_t val = ((union _cbor_float_helper){.as_float = value}).as_uint;
  uint16_t res;
  uint8_t exp = (uint8_t)((val & 0x7F800000u) >>
                          23u); /* 0b0111_1111_1000_0000_0000_0000_0000_0000 */
  uint32_t mant =
      val & 0x7FFFFFu; /* 0b0000_0000_0111_1111_1111_1111_1111_1111 */
  if (exp == 0xFF) {   /* Infinity or NaNs */
    if (isnan(value)) {
      /* Preserve the sign bit and NaN payload. The top 10 bits of the 23-bit
       * single-precision mantissa map directly onto the 10-bit half-precision
       * mantissa. If the payload fits entirely in the bottom 13 bits (which
       * cannot be represented in half precision), fall back to a quiet NaN
       * to avoid accidentally producing an infinity encoding (mantissa == 0).
       * Note: signaling NaN payloads are preserved on a best-effort basis;
       * some CPUs canonicalize them to quiet NaNs when loaded into registers.
       * See https://github.com/PJK/libcbor/issues/215 */
      uint16_t half_mant = (uint16_t)(mant >> 13u);
      if (half_mant == 0) half_mant = 0x0200u; /* quiet NaN fallback */
      res = (uint16_t)((val & 0x80000000u) >> 16u | 0x7C00u | half_mant);
    } else {
      // If the mantissa is non-zero, we have a NaN, but those are handled
      // above. See
      // https://en.wikipedia.org/wiki/Half-precision_floating-point_format
      CBOR_ASSERT(mant == 0u);
      res = (uint16_t)((val & 0x80000000u) >> 16u | 0x7C00u);
    }
  } else if (exp == 0x00) {
    /* Zero, or a subnormal. Every subnormal single is smaller than 2^-126,
     * far below half the smallest half-precision subnormal (2^-24), so it
     * rounds to zero. Shifting the significand down instead would
     * reinterpret it as a half-precision significand, dropping the exponent
     * and yielding a value of up to 1023 * 2^-24. The sign bit is preserved
     * so that tiny negative values round to negative zero, as below. */
    res = (uint16_t)((val & 0x80000000u) >> 16u);
  } else { /* Normal numbers */
    int8_t logical_exp = (int8_t)(exp - 127);
    CBOR_ASSERT(logical_exp == exp - 127);

    // Now we know that 2^exp <= 0 logically
    if (logical_exp < -25) {
      /* Below half the smallest half-precision subnormal (2^-24); round to
       * zero. The sign bit is preserved so that small negative values round
       * to negative zero rather than positive zero. */
      res = (uint16_t)((val & 0x80000000u) >> 16u);
    } else if (logical_exp < -14) {
      /* A half-precision subnormal, counted in units of 2^-24. The value is
       * the 24-bit significand (with the implicit leading one) times
       * 2^(logical_exp + 1), so shift it right by -logical_exp - 1 (14 to 24
       * places), rounding half away from zero for simplicity. Values in
       * [2^-25, 2^-24) round up to 2^-24. Rounding up from the largest
       * subnormal carries into the exponent field, which correctly yields
       * the smallest normal number, 2^-14. */
      uint32_t significand = mant | 0x800000u;
      uint8_t shift = (uint8_t)(-logical_exp - 1);
      res = (uint16_t)((val & 0x80000000u) >> 16u |
                       (significand + (1u << (shift - 1u))) >> shift);
    } else if (logical_exp > 15) {
      /* Too large to represent as a half-precision number (the largest
       * finite half is 65504). Without this check, the exponent bits below
       * would overflow past the 5-bit exponent field and corrupt the sign
       * and mantissa bits, silently producing an unrelated finite value or
       * a NaN instead of a correctly rounded result. Saturate to signed
       * infinity instead, which is what other half-precision converters do
       * for out-of-range finite inputs. */
      res = (uint16_t)((val & 0x80000000u) >> 16u | 0x7C00u);
    } else {
      res = (uint16_t)((val & 0x80000000u) >> 16u |
                       ((((uint8_t)logical_exp) + 15u) << 10u) |
                       (uint16_t)(mant >> 13u));
    }
  }
  return _cbor_encode_uint16(res, buffer, buffer_size, 0xE0);
}

size_t cbor_encode_single(float value, unsigned char* buffer,
                          size_t buffer_size) {
  // The bit pattern is copied verbatim, so NaN sign and payload bits are
  // preserved. Signaling NaN payloads are preserved on a best-effort basis;
  // some CPUs canonicalize them to quiet NaNs when loaded into registers.
  // See https://github.com/PJK/libcbor/issues/215
  // TODO: Broken on systems that do not use IEEE 754
  return _cbor_encode_uint32(
      ((union _cbor_float_helper){.as_float = value}).as_uint, buffer,
      buffer_size, 0xE0);
}

size_t cbor_encode_double(double value, unsigned char* buffer,
                          size_t buffer_size) {
  // See `cbor_encode_single` regarding NaNs
  // TODO: Broken on systems that do not use IEEE 754
  return _cbor_encode_uint64(
      ((union _cbor_double_helper){.as_double = value}).as_uint, buffer,
      buffer_size, 0xE0);
}

size_t cbor_encode_break(unsigned char* buffer, size_t buffer_size) {
  return _cbor_encode_byte(0xFF, buffer, buffer_size);
}

size_t cbor_encode_ctrl(uint8_t value, unsigned char* buffer,
                        size_t buffer_size) {
  // RFC 8949, Section 3.3: "An encoder MUST NOT issue two-byte sequences that
  // start with 0xf8 (major type 7, additional information 24) and continue
  // with a byte less than 0x20". Simple values 24 to 31 are reserved and have
  // no well-formed encoding.
  if (value <= 23) {
    if (buffer_size >= 1) {
      buffer[0] = (unsigned char)(0xE0 + value);
      return 1;
    }
    return 0;
  }
  if (_cbor_is_reserved_simple_value(value) || buffer_size < 2) {
    return 0;
  }
  buffer[0] = 0xF8;
  buffer[1] = value;
  return 2;
}
