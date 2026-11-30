/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include <math.h>
#include <string.h>
#include "assertions.h"
#include "cbor.h"

unsigned char buffer[512];

static void test_bools(void** _state _CBOR_UNUSED) {
  assert_size_equal(1, cbor_encode_bool(false, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF4}), 1);
  assert_size_equal(1, cbor_encode_bool(true, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF5}), 1);
}

static void test_null(void** _state _CBOR_UNUSED) {
  assert_size_equal(1, cbor_encode_null(buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF6}), 1);
}

static void test_undef(void** _state _CBOR_UNUSED) {
  assert_size_equal(1, cbor_encode_undef(buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF7}), 1);
}

static void test_simple_values(void** _state _CBOR_UNUSED) {
  // 0..23 use the one-byte encoding
  assert_size_equal(1, cbor_encode_ctrl(0, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xE0}), 1);
  assert_size_equal(1, cbor_encode_ctrl(19, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF3}), 1);
  assert_size_equal(1, cbor_encode_ctrl(20, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF4}), 1);
  assert_size_equal(1, cbor_encode_ctrl(23, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF7}), 1);

  // 32..255 use the two-byte encoding
  assert_size_equal(2, cbor_encode_ctrl(32, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF8, 0x20}), 2);
  assert_size_equal(2, cbor_encode_ctrl(255, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF8, 0xFF}), 2);

  // 24..31 are reserved by RFC 8949 and have no well-formed encoding. The
  // encoder does not reject them; this pins the current (ill-formed) output
  // so that any change is deliberate.
  assert_size_equal(2, cbor_encode_ctrl(24, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF8, 0x18}), 2);
  assert_size_equal(2, cbor_encode_ctrl(31, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF8, 0x1F}), 2);

  // Insufficient buffer
  assert_size_equal(0, cbor_encode_ctrl(0, buffer, 0));
  assert_size_equal(0, cbor_encode_ctrl(32, buffer, 1));
}

static void test_break(void** _state _CBOR_UNUSED) {
  assert_size_equal(1, cbor_encode_break(buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xFF}), 1);
}

/* Check that encode(decode(buffer)) = buffer for a valid half-float in the
 * buffer.*/
static void assert_half_float_codec_identity(void) {
  unsigned char secondary_buffer[3];
  struct cbor_load_result res;
  // Load and check data in buffer
  cbor_item_t* half_float = cbor_load(buffer, 3, &res);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_true(cbor_isa_float_ctrl(half_float));
  assert_true(cbor_is_float(half_float));
  assert_size_equal(cbor_float_get_width(half_float), CBOR_FLOAT_16);
  // Encode again and check equality
  assert_size_equal(3, cbor_encode_half(cbor_float_get_float2(half_float),
                                        secondary_buffer, 3));
  assert_memory_equal(buffer, secondary_buffer, 3);
  cbor_decref(&half_float);
}

static void test_half(void** _state _CBOR_UNUSED) {
  assert_size_equal(3, cbor_encode_half(1.5f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x3E, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-0.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x80, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(0.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(65504.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7B, 0xFF}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(0.00006103515625f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x04, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-4.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xC4, 0x00}), 3);
  assert_half_float_codec_identity();

  /* Smallest representable value */
  assert_size_equal(3, cbor_encode_half(5.960464477539063e-8f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x01}), 3);
  assert_half_float_codec_identity();

  /* Smaller than the smallest, approximate magnitude representation */
  assert_size_equal(3, cbor_encode_half(5.960464477539062e-8f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x01}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(4.172325134277344e-7f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x07}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(6.097555160522461e-5f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x03, 0xff}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(6.100535392761231e-5f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x04, 0x00}), 3);
  assert_half_float_codec_identity();

  /* Smaller than the smallest and even the magnitude cannot be represented,
     round off to zero. Sign bit is preserved. */
  assert_size_equal(3, cbor_encode_half(1e-25f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-1e-25f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x80, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(1.1920928955078125e-7, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x00, 0x02}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-1.1920928955078124e-7, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x80, 0x02}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(INFINITY, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();
}

/* Encode the single-precision float with the given bit pattern and check it
 * comes out as the expected half-precision bytes. Bit patterns are used
 * instead of literals because subnormal literals are not portable. */
static void assert_half_from_bits(uint32_t bits, unsigned char hi,
                                  unsigned char lo) {
  float value;
  memcpy(&value, &bits, sizeof(value));
  assert_size_equal(3, cbor_encode_half(value, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, hi, lo}), 3);
  assert_half_float_codec_identity();
}

/* Check that buffer holds a valid half-precision CBOR NaN with the expected
 * sign (0 = positive, non-zero = negative), then verify encode/decode
 * round-trip. The exact payload bits are not checked because the C NAN
 * constant has platform-specific bit patterns (e.g. MIPS legacy NaN). */
static void assert_half_nan_and_roundtrip(int negative) {
  /* CBOR additional info 0xF9 = half-precision float */
  assert_int_equal(buffer[0], 0xF9);
  /* Sign bit */
  if (negative) {
    assert_true(buffer[1] & 0x80);
  } else {
    assert_false(buffer[1] & 0x80);
  }
  /* All five exponent bits must be set (= 0x1F) for NaN/Inf */
  assert_true((buffer[1] & 0x7C) == 0x7C);
  /* Mantissa must be non-zero to distinguish NaN from Infinity */
  assert_true((buffer[1] & 0x03) || buffer[2]);
  assert_half_float_codec_identity();
}

static void test_half_special(void** _state _CBOR_UNUSED) {
  /* The C NAN constant has platform-specific bits (e.g. MIPS legacy NaN
   * uses bit 22 = 0 for quiet NaN, opposite of IEEE 754-2008). We only
   * check that the result is a structurally valid half-precision NaN and
   * that it round-trips correctly. */
  assert_size_equal(3, cbor_encode_half(NAN, buffer, 512));
  assert_half_nan_and_roundtrip(0);

  assert_size_equal(3, cbor_encode_half(nanf("2"), buffer, 512));
  assert_half_nan_and_roundtrip(0);

  /* Negative NaN: sign bit must be preserved. */
  assert_size_equal(3, cbor_encode_half(-NAN, buffer, 512));
  assert_half_nan_and_roundtrip(1);

  /* NaN with payload bits in the top 10 of the mantissa: payload is
   * preserved in half precision. Bit pattern 0x7FC02000 has the IEEE quiet
   * bit (bit 22) and bit 13 set; after >> 13 the half mantissa is 0x201.
   * This specific bit pattern is used (rather than a C NaN constant) to get
   * deterministic results across platforms. */
  float nan_with_payload;
  uint32_t nan_bits = 0x7FC02000u;
  memcpy(&nan_with_payload, &nan_bits, sizeof(nan_with_payload));
  assert_size_equal(3, cbor_encode_half(nan_with_payload, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7E, 0x01}), 3);
  assert_half_float_codec_identity();
}

static void test_half_infinity(void** _state _CBOR_UNUSED) {
  assert_size_equal(3, cbor_encode_half(INFINITY, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-INFINITY, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xFC, 0x00}), 3);
  assert_half_float_codec_identity();
}

/* Finite values whose magnitude is too large for half precision (the
 * largest finite half is 65504) must saturate to +-Infinity rather than
 * producing a wrong finite value or a NaN. Before this test was added,
 * cbor_encode_half computed an exponent field wider than the 5 bits half
 * precision has room for, so the extra bits bled into the sign bit and
 * mantissa, silently corrupting the result instead of raising it to
 * infinity. */
static void test_half_overflow_to_infinity(void** _state _CBOR_UNUSED) {
  /* The normal-number path truncates the significand, so anything in
   * [65504, 65536) still encodes as the largest finite half. 65536 is the
   * first value whose exponent no longer fits. */
  assert_size_equal(3, cbor_encode_half(65535.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7B, 0xFF}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(65536.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-65536.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xFC, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(70000.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-70000.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xFC, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(100000.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-100000.0f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xFC, 0x00}), 3);
  assert_half_float_codec_identity();

  /* The largest finite single-precision float. */
  assert_size_equal(3, cbor_encode_half(3.4028234663852886e+38f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0x7C, 0x00}), 3);
  assert_half_float_codec_identity();

  assert_size_equal(3, cbor_encode_half(-3.4028234663852886e+38f, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xF9, 0xFC, 0x00}), 3);
  assert_half_float_codec_identity();
}

/* Subnormal singles (biased exponent 0, non-zero significand) are all
 * smaller than 2^-126, far below the smallest half-precision subnormal
 * (2^-24), and must round to signed zero. cbor_encode_half used to shift
 * their significand into the half-precision significand field, which drops
 * the exponent and encodes an unrelated value of up to 1023 * 2^-24: the
 * largest subnormal single, 1.17549421e-38, came out as 6.0975552e-05. That
 * also broke monotonicity, since the smallest normal single is larger and
 * has always encoded as zero. */
static void test_half_underflow_to_zero(void** _state _CBOR_UNUSED) {
  /* Smallest positive subnormal single, 2^-149 */
  assert_half_from_bits(0x00000001u, 0x00, 0x00);
  assert_half_from_bits(0x80000001u, 0x80, 0x00);

  /* Largest subnormal whose significand vanishes when shifted by 13 */
  assert_half_from_bits(0x00001FFFu, 0x00, 0x00);

  /* First subnormal that used to encode as a non-zero half (0x0001) */
  assert_half_from_bits(0x00002000u, 0x00, 0x00);
  assert_half_from_bits(0x80002000u, 0x80, 0x00);

  /* Used to encode as 0x0100 = 1.5258789e-05 */
  assert_half_from_bits(0x00200000u, 0x00, 0x00);

  /* Largest subnormal single, 1.17549421e-38; used to encode as 0x03FF =
   * 6.0975552e-05, the largest half-precision subnormal */
  assert_half_from_bits(0x007FFFFFu, 0x00, 0x00);
  assert_half_from_bits(0x807FFFFFu, 0x80, 0x00);

  /* Smallest normal single, 1.17549435e-38, is larger than every value above
   * and has always encoded as zero */
  assert_half_from_bits(0x00800000u, 0x00, 0x00);
  assert_half_from_bits(0x80800000u, 0x80, 0x00);
}

/* Values in [2^-25, 2^-24) are at least half the smallest half-precision
 * subnormal and round up to it, consistent with the round-half-away-from-zero
 * rule used for the rest of the subnormal range. They used to round to zero
 * because the underflow cutoff was one binade too high. */
static void test_half_round_to_smallest_subnormal(void** _state _CBOR_UNUSED) {
  /* Largest single below 2^-25 still rounds to zero */
  assert_half_from_bits(0x32FFFFFFu, 0x00, 0x00);
  assert_half_from_bits(0xB2FFFFFFu, 0x80, 0x00);

  /* 2^-25, exactly half of 2^-24, rounds away from zero */
  assert_half_from_bits(0x33000000u, 0x00, 0x01);
  assert_half_from_bits(0xB3000000u, 0x80, 0x01);

  /* 1.5 * 2^-25 */
  assert_half_from_bits(0x33400000u, 0x00, 0x01);

  /* Largest single below 2^-24 */
  assert_half_from_bits(0x337FFFFFu, 0x00, 0x01);
  assert_half_from_bits(0xB37FFFFFu, 0x80, 0x01);

  /* 2^-24 itself */
  assert_half_from_bits(0x33800000u, 0x00, 0x01);
}

/* Check that buffer holds a single-precision CBOR NaN with the given sign
 * bit (0x80 or 0x00), then verify that decoding and encoding it again
 * reproduces the bytes. The payload bits are not checked because the C NAN
 * constant has platform-specific bit patterns (e.g. MIPS legacy NaN). */
static void assert_single_nan_and_roundtrip(unsigned char sign_bit) {
  assert_int_equal(buffer[0], 0xFA);
  assert_int_equal(buffer[1] & 0x80, sign_bit);

  struct cbor_load_result res;
  cbor_item_t* item = cbor_load(buffer, 5, &res);
  assert_non_null(item);
  assert_true(cbor_float_get_width(item) == CBOR_FLOAT_32);
  assert_true(isnan(cbor_float_get_float4(item)));

  unsigned char secondary_buffer[5];
  assert_size_equal(
      5, cbor_encode_single(cbor_float_get_float4(item), secondary_buffer, 5));
  assert_memory_equal(buffer, secondary_buffer, 5);
  cbor_decref(&item);
}

static void assert_double_nan_and_roundtrip(unsigned char sign_bit) {
  assert_int_equal(buffer[0], 0xFB);
  assert_int_equal(buffer[1] & 0x80, sign_bit);

  struct cbor_load_result res;
  cbor_item_t* item = cbor_load(buffer, 9, &res);
  assert_non_null(item);
  assert_true(cbor_float_get_width(item) == CBOR_FLOAT_64);
  assert_true(isnan(cbor_float_get_float8(item)));

  unsigned char secondary_buffer[9];
  assert_size_equal(
      9, cbor_encode_double(cbor_float_get_float8(item), secondary_buffer, 9));
  assert_memory_equal(buffer, secondary_buffer, 9);
  cbor_decref(&item);
}

static void test_float(void** _state _CBOR_UNUSED) {
  assert_size_equal(5, cbor_encode_single(3.4028234663852886e+38, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xFA, 0x7F, 0x7F, 0xFF, 0xFF}),
                      5);

  assert_size_equal(5, cbor_encode_single(NAN, buffer, 512));
  assert_single_nan_and_roundtrip(0x00);

  assert_size_equal(5, cbor_encode_single(nanf("3"), buffer, 512));
  assert_single_nan_and_roundtrip(0x00);

  assert_size_equal(5, cbor_encode_single(-NAN, buffer, 512));
  assert_single_nan_and_roundtrip(0x80);

  /* Quiet NaN with a payload: bit 22 (quiet) plus payload bits. Built from
   * a bit pattern rather than a C NaN constant for deterministic results
   * across platforms. */
  float nan_with_payload;
  uint32_t nan_bits = 0xFFC12345u;
  memcpy(&nan_with_payload, &nan_bits, sizeof(nan_with_payload));
  assert_size_equal(5, cbor_encode_single(nan_with_payload, buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xFA, 0xFF, 0xC1, 0x23, 0x45}),
                      5);
  assert_single_nan_and_roundtrip(0x80);

  assert_size_equal(5, cbor_encode_single(strtof("Inf", NULL), buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xFA, 0x7F, 0x80, 0x00, 0x00}),
                      5);

  assert_size_equal(5, cbor_encode_single(strtof("-Inf", NULL), buffer, 512));
  assert_memory_equal(buffer, ((unsigned char[]){0xFA, 0xFF, 0x80, 0x00, 0x00}),
                      5);
}

static void test_double(void** _state _CBOR_UNUSED) {
  assert_size_equal(9, cbor_encode_double(1.0e+300, buffer, 512));
  assert_memory_equal(
      buffer,
      ((unsigned char[]){0xFB, 0x7E, 0x37, 0xE4, 0x3C, 0x88, 0x00, 0x75, 0x9C}),
      9);

  assert_size_equal(9, cbor_encode_double(nan(""), buffer, 512));
  assert_double_nan_and_roundtrip(0x00);

  assert_size_equal(9, cbor_encode_double(nan("3"), buffer, 512));
  assert_double_nan_and_roundtrip(0x00);

  assert_size_equal(9, cbor_encode_double(-nan(""), buffer, 512));
  assert_double_nan_and_roundtrip(0x80);

  /* Quiet NaN with a payload: bit 51 (quiet) plus payload bits. Built from
   * a bit pattern rather than a C NaN constant for deterministic results
   * across platforms. */
  double nan_with_payload;
  uint64_t nan_bits = 0xFFF8123456789ABCull;
  memcpy(&nan_with_payload, &nan_bits, sizeof(nan_with_payload));
  assert_size_equal(9, cbor_encode_double(nan_with_payload, buffer, 512));
  assert_memory_equal(
      buffer,
      ((unsigned char[]){0xFB, 0xFF, 0xF8, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC}),
      9);
  assert_double_nan_and_roundtrip(0x80);

  assert_size_equal(9, cbor_encode_double(strtod("Inf", NULL), buffer, 512));
  assert_memory_equal(
      buffer,
      ((unsigned char[]){0xFB, 0x7F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}),
      9);

  assert_size_equal(9, cbor_encode_double(strtod("-Inf", NULL), buffer, 512));
  assert_memory_equal(
      buffer,
      ((unsigned char[]){0xFB, 0xFF, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}),
      9);
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_bools),
      cmocka_unit_test(test_null),
      cmocka_unit_test(test_undef),
      cmocka_unit_test(test_simple_values),
      cmocka_unit_test(test_break),
      cmocka_unit_test(test_half),
      cmocka_unit_test(test_float),
      cmocka_unit_test(test_double),
      cmocka_unit_test(test_half_special),
      cmocka_unit_test(test_half_infinity),
      cmocka_unit_test(test_half_overflow_to_infinity),
      cmocka_unit_test(test_half_underflow_to_zero),
      cmocka_unit_test(test_half_round_to_smallest_subnormal),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}
