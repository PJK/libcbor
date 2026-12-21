Template:

- [Fix issue X in feature Y](https://github.com/PJK/libcbor/pull/XXX) (by [YYY](https://github.com/YYY))

Next
---------------------

- BREAKING: [`cbor_encode_ctrl` no longer emits the reserved simple values 24 to 31](https://github.com/PJK/libcbor/pull/505) (by [sage-mode-hunter](https://github.com/sage-mode-hunter))
  - RFC 8949 Section 3.3 states that an encoder must not issue `0xF8` followed by a byte below `0x20`, and libcbor's own decoders reject such input ([#445](https://github.com/PJK/libcbor/pull/445)). `cbor_encode_ctrl` emitted it anyway, so an application that built a ctrl item from an unvalidated simple value produced output that no conformant decoder accepts
  - `cbor_encode_ctrl` now returns 0 without writing for these values, and `cbor_serialized_size`, `cbor_serialize`, `cbor_serialize_float_ctrl`, and `cbor_serialize_alloc` fail for items carrying them, as they already do for tags with no item. Simple values 0 to 23 and 32 to 255 are unaffected
- [Make `cbor_copy`, `cbor_copy_definite`, `cbor_serialize*`, `cbor_serialized_size`, `cbor_structurally_equal`, and `cbor_describe` iterative, so that deeply nested items no longer overflow small native stacks](https://github.com/PJK/libcbor/pull/507) (reported by [ApexBound-tech](https://github.com/ApexBound-tech) in [#506](https://github.com/PJK/libcbor/issues/506))
  - `cbor_serialize*`, `cbor_serialized_size`, `cbor_structurally_equal`, and `cbor_describe` now allocate a temporary buffer for deeply nested items. If that fails, they fall back to recursion, which uses less stack than before but still grows with the depth
  - `cbor_copy` and `cbor_copy_definite` are also faster, especially for text strings

0.15.2 (2026-12-19)
---------------------

- [Fix heap buffer overflow in indefinite arrays, maps, strings, and byte strings when built with a `CBOR_BUFFER_GROWTH` below 2](https://github.com/PJK/libcbor/security/advisories/GHSA-jjp4-73pq-ppx9)
  - Configuration now rejects `CBOR_BUFFER_GROWTH` values that are not decimal numbers greater than 1
- [Fix `cbor_load` leaving `read` and `error.position` uninitialized on empty input](https://github.com/PJK/libcbor/pull/489) (by [sage-mode-hunter](https://github.com/sage-mode-hunter))
- [Fix linking clients that define `DEBUG` against non-`DEBUG` (Release, MSVC) builds, where inline `cbor_decref` referenced `_cbor_enable_assert`](https://github.com/PJK/libcbor/pull/496) (reported by [fakstos](https://github.com/fakstos) in [#494](https://github.com/PJK/libcbor/pull/494))
- [Fix `cbor_load` counting a definite array or map header's length bytes toward its preallocation budget](https://github.com/PJK/libcbor/pull/487) (by [arib06](https://github.com/arib06))
- [Escape C0 control characters, `DEL`, and backslashes in `cbor_describe` string output](https://github.com/PJK/libcbor/pull/488) (by [sage-mode-hunter](https://github.com/sage-mode-hunter))

0.15.1 (2026-12-02)
---------------------

- [Fix `cbor_encode_half` rounding of values too small for half precision](https://github.com/PJK/libcbor/pull/477) (by [sage-mode-hunter](https://github.com/sage-mode-hunter))
  - Subnormal singles now encode as signed zero instead of unrelated non-zero values, and values in [2^-25, 2^-24) round to 2^-24 instead of zero
- [Fix use-after-free in `cbor_array_replace`, `cbor_array_set`, and `cbor_tag_set_item` when the new value is, or is owned by, the item being replaced](https://github.com/PJK/libcbor/pull/479) (reported by [mzfr](https://github.com/mzfr))
- [Fix NULL dereference in `cbor_copy`, `cbor_copy_definite`, and `cbor_describe` when a tag has no item set](https://github.com/PJK/libcbor/pull/480) (based on [#476](https://github.com/PJK/libcbor/pull/476) by [mzfr](https://github.com/mzfr))
- [Fix `cbor_string_codepoint_count` returning 0 for valid indefinite strings](https://github.com/PJK/libcbor/pull/482) (based on [#476](https://github.com/PJK/libcbor/pull/476) by [mzfr](https://github.com/mzfr))
  - It now returns the sum of the chunks' codepoint counts, or 0 if any chunk is not valid UTF-8
- [Assert in Debug builds that `cbor_string_length`, `cbor_string_handle`, `cbor_bytestring_length`, and `cbor_bytestring_handle` are given definite items, as documented](https://github.com/PJK/libcbor/pull/482)

0.15.0 (2026-11-15)
---------------------

- BREAKING: [Preallocate definite arrays and maps in `cbor_load` only as far as the input can hold their items](https://github.com/PJK/libcbor/pull/469) ([#418](https://github.com/PJK/libcbor/issues/418), based on [#456](https://github.com/PJK/libcbor/pull/456) by [nabbi](https://github.com/nabbi))
  - Headers can declare up to 2^64 − 1 items, which `cbor_load` used to preallocate before reading any, so 5 bytes of input could request gigabytes. Declarations above `CBOR_MAX_UNCHECKED_DECLARED_SIZE` (new CMake option, 16 by default) are now preallocated only as far as the rest of the input can hold their items, and grow if more arrive. Valid input is preallocated as before
  - Inputs declaring more items than can be allocated now fail with the error found further on, usually `CBOR_ERR_NOTENOUGHDATA`, and its position, instead of `CBOR_ERR_MEMERROR` or an out-of-memory kill. Clients that read more data on `CBOR_ERR_NOTENOUGHDATA` will keep reading on such inputs and need their own input size limit
  - Maps of 2^63 pairs or more on 64-bit platforms, and arrays of 2^32 items or more and maps of 2^31 pairs or more on 32-bit platforms, still fail with `CBOR_ERR_MEMERROR` after the header, since their item count does not fit in `size_t`
  - No public API change. The internal `struct _cbor_decoder_context` and `struct _cbor_stack_record` change layout. Their headers are installed, and code that uses them with the exported `cbor_builder_*` callbacks and `_cbor_stack_push` (as `examples/cjson2cbor.c` does) must be rebuilt
  - Removed the test-only `SANE_MALLOC` CMake option; the tests it enabled no longer depend on how `malloc` handles huge requests
- [Make `_cbor_builder_append` and `_cbor_decref_free` iterative so `cbor_load` and `cbor_decref` run in constant native stack space regardless of nesting depth](https://github.com/PJK/libcbor/pull/470) (reported by [PwnToday](https://github.com/PwnToday) in [#464](https://github.com/PJK/libcbor/issues/464))
  - Previously, completing deeply nested definite arrays, definite maps, or tags up to `CBOR_MAX_STACK_SIZE` (`2048`) recursed on the call stack in `_cbor_builder_append`, and deallocating deep item trees recursed in `_cbor_decref_free`, overflowing constrained thread stacks or unoptimized/ASan stacks
- [Add `CBOR_TAG_*` macro constants in `cbor/tags.h` for the 15 tag numbers defined in RFC 8949 Section 3.4, Table 5](https://github.com/PJK/libcbor/pull/468) ([#166](https://github.com/PJK/libcbor/issues/166))
- [Document that item arguments must be valid and non-`NULL` unless stated otherwise, and assert it in Debug builds](https://github.com/PJK/libcbor/pull/460) ([#457](https://github.com/PJK/libcbor/issues/457))
- BREAKING: [Stop exporting the internal `_cbor_map_add_key` and `_cbor_map_add_value`](https://github.com/PJK/libcbor/pull/459) ([#458](https://github.com/PJK/libcbor/issues/458)); use `cbor_map_add` instead
- [Stop linking the math library](https://github.com/PJK/libcbor/pull/455)
  - libcbor no longer calls `ldexp` ([#453](https://github.com/PJK/libcbor/pull/453)), so the build no longer checks for it or links `-lm` where `ldexp` is not in libc ([#169](https://github.com/PJK/libcbor/issues/169)). Code that relied on libcbor to pull in libm must link it itself
- [Declare copyright and license information in SPDX form, following the REUSE specification](https://github.com/PJK/libcbor/pull/452) ([#430](https://github.com/PJK/libcbor/issues/430))
  - Source headers now carry `SPDX-FileCopyrightText` and `SPDX-License-Identifier` tags; data, documentation, and configuration files are covered by `REUSE.toml`; license texts are in `LICENSES/`
  - libcbor remains MIT-licensed. Third-party parts are now labeled explicitly: the vendored CBOR WG test vectors (BSD-2-Clause), `FindCMocka.cmake` (BSD-3-Clause), `LibFindMacros.cmake` and `oss-fuzz/build.sh` (Apache-2.0), and `JoinPaths.cmake` (MIT OR CC0-1.0)
- [Reimplement half-precision float decoding without the RFC 7049 reference code](https://github.com/PJK/libcbor/pull/453)
  - The previous implementation was the BSD-2-Clause reference decoder from RFC 7049 Appendix D. The new one builds the single-precision bit pattern directly
- [Allow building the library and examples without a C++ compiler when tests are disabled](https://github.com/PJK/libcbor/pull/451) (by [fhgffy](https://github.com/fhgffy))
  - Requires CMake 3.12 or newer. Older CMake versions and `WITH_TESTS=ON` still need a C++ compiler
- BREAKING: [`cbor_encode_single` and `cbor_encode_double` now preserve NaN sign and payload bits](https://github.com/PJK/libcbor/pull/447)
  - Previously, every NaN was encoded as the canonical quiet NaN (`0x7FC00000` / `0x7FF8000000000000`), discarding the sign and payload. The bit pattern is now copied verbatim, matching `cbor_encode_half` since 0.14.0 ([#412](https://github.com/PJK/libcbor/pull/412)) and making decode/encode round trips of NaNs lossless at all three widths
  - As with half-floats, signaling NaN payloads are preserved on a best-effort basis: some CPUs (x87) set the quiet bit when the value passes through a register
  - Clients that relied on NaNs normalizing to the canonical encoding will see different output
- [Run the CBOR Working Group test vectors as part of the test suite](https://github.com/PJK/libcbor/pull/446)
  - The `.cbor` containers from <https://github.com/cbor-wg/cbor-test-vectors> (BSD-2-Clause) are vendored in `test/data/cbor-test-vectors`; 1381 vectors, of which 3 known deviations (validity checks) are listed as expected failures in `test/cbor_test_vectors_test.c`, plus 12 signaling NaNs whose payload survives the round trip only on FPUs that do not quiet them
- BREAKING: [Decoders now accept all well-formed simple values](https://github.com/PJK/libcbor/pull/445)
  - Previously, `cbor_load` and `cbor_stream_decode` rejected the unassigned simple values 0 to 19 (`0xE0` to `0xF3`) and 32 to 255 (`0xF8 0x20` to `0xF8 0xFF`) with `CBOR_ERR_MALFORMATED` / `CBOR_DECODER_ERROR`, even though RFC 8949 Section 3.3 defines them as well-formed and `cbor_build_ctrl` could already produce them. They are now decoded into ctrl items readable through `cbor_ctrl_value`. `0xF8` followed by a byte below `0x20` remains a well-formedness error as specified
  - New `simple_value` member appended to `struct cbor_callbacks` and a matching `cbor_null_simple_value_callback` no-op. Like all other members, it must be set: existing callback sets that do not initialize it (e.g. designated initializers that predate the member) will dereference `NULL` on such input. Use `cbor_null_simple_value_callback` to ignore these values, or start from `cbor_empty_callbacks`
  - Discovered by running the [CBOR Working Group test vectors](https://github.com/cbor-wg/cbor-test-vectors) (`rfc8949-appendixA/mt7-simple`)
- BREAKING: [Do not allocate zero-byte buffers for empty items, fixing creation and decoding failures on platforms and custom allocators where `malloc(0)` returns `NULL`](https://github.com/PJK/libcbor/pull/437) (by [afonsojanu](https://github.com/afonsojanu), reported by [hglee](https://github.com/hglee) in [#427](https://github.com/PJK/libcbor/issues/427))
  - Affected `cbor_new_definite_array(0)`, `cbor_new_definite_map(0)`, `cbor_build_bytestring(_, 0)`, `cbor_build_string("")`, `cbor_build_stringn(_, 0)`, `cbor_copy_definite` of indefinite strings with no data, and `cbor_load`/`cbor_stream_decode` (via the builder) for any input containing an empty string, bytestring, array, or map
  - `cbor_array_handle`, `cbor_map_handle`, `cbor_bytestring_handle`, and `cbor_string_handle` now return `NULL` for empty definite items on all platforms (previously an implementation-defined `malloc(0)` result, non-`NULL` on glibc/macOS). The pointer was never valid to dereference; code that asserted it was non-`NULL` or passed it to `memcpy` & co. with a zero length must be adjusted
  - Custom `free` implementations installed via `cbor_set_allocs` must accept `NULL` (as the standard `free` does); it is now passed for every empty item that is deallocated
- [Fix `cbor_encode_half` producing corrupted output for values outside the half-precision range](https://github.com/PJK/libcbor/pull/439) (by [afonsojanu](https://github.com/afonsojanu))
  - Finite inputs with magnitude >= 65536 previously overflowed the 5-bit exponent field into the sign and mantissa bits, silently encoding an unrelated finite value or a NaN (e.g. `100000.0f` encoded as NaN, `1e30f` as `-12.6172`). Such values now saturate to signed infinity, consistent with `INFINITY` inputs
- ABI BREAKING: [Inline `cbor_incref` and `cbor_decref` fast paths](https://github.com/PJK/libcbor/pull/434)
  - `cbor_incref` and `cbor_decref` are now `static inline` in `cbor/common.h`; the deallocation branch of `cbor_decref` moved into a new exported helper `_cbor_decref_free`. Source-compatible — same signatures and semantics — but the two symbols are no longer exported from the shared library, so binaries relying on their extern resolution (including `dlsym`) will fail to link against the new `.so`. Rebuilding against the updated headers is sufficient.

0.14.1 (2026-11-14)
---------------------

- SECURITY: Fix two bugs in `cbor_stream_decode` bounds checks for string and byte string lengths (reported by [Tajwarbot](https://github.com/Tajwarbot))
  - [GHSA-frh9-3gqx-pqg2](https://github.com/PJK/libcbor/security/advisories/GHSA-frh9-3gqx-pqg2): On platforms where `size_t` is narrower than 8 bytes, 8B lengths (`0x5B`, `0x7B`) were truncated before being checked against the input buffer, while the callback received the original 64-bit length. A callback that processed `length` bytes in 64-bit arithmetic could read past the end of the buffer. Affected 0.9.0 and newer; `cbor_load` was never affected
  - [GHSA-pj89-8hch-p7vp](https://github.com/PJK/libcbor/security/advisories/GHSA-pj89-8hch-p7vp): `cbor_decoder_result.required` overflowed for very large declared lengths, so it could come back smaller than the number of bytes already provided. Clients following the documented "accumulate `required` bytes, then retry" loop could spin forever. Affected 0.8.0 and newer, on all platforms
  - `required` now saturates at `SIZE_MAX`, which signals a claim that the address space can never satisfy

0.14.0 (2026-04-07)
---------------------

- [Fix NULL dereference in `cbor_move`, `cbor_serialized_size`, and `cbor_serialize_tag` when a tag has no item set](https://github.com/PJK/libcbor/pull/420) (reported by [Benjamin608608](https://github.com/Benjamin608608))
- [Document large-allocation risk in `cbor_load` and clarify test-only CMake flags](https://github.com/PJK/libcbor/pull/422)
- [Fix NULL dereference in `cbor_copy`/`cbor_copy_definite` on allocation failure](https://github.com/PJK/libcbor/pull/419) (reported by [Benjamin608608](https://github.com/Benjamin608608))
- [Explicitly guard against `size * 2` overflow in `cbor_builder_map_start_callback`](https://github.com/PJK/libcbor/pull/421) (reported by [Benjamin608608](https://github.com/Benjamin608608))
- [Only generate CMake coverage build targets when explicitly enabled](https://github.com/PJK/libcbor/issues/383)
- [Fix CMake feature macro names and ensure `_CBOR_NODISCARD` is defined with `[[nodiscard]]`](https://github.com/PJK/libcbor/pull/385)
- [Fix integer overflow in `cbor_copy_definite()` when accumulating indefinite bytestring/string chunk lengths](https://github.com/PJK/libcbor/pull/387)
- [Add bounds check in `cbor_array_get()` to return NULL on out-of-bounds access](https://github.com/PJK/libcbor/pull/388)
- BREAKING: [`cbor_tag_set_item` now releases the reference to the previous tagged item](https://github.com/PJK/libcbor/pull/391)
  - Previously, replacing the tagged item would leak the old item's reference. If you were manually releasing the old item before calling `cbor_tag_set_item`, you should remove the extra `cbor_decref`.
- Potentially BREAKING: [`cbor_tag_item` now returns NULL if the tag has no item set](https://github.com/PJK/libcbor/pull/392)
  - Previously, this would be undefined behavior (NULL pointer dereference), so no valid clients should be affected.
- Potentially BUILD BREAKING: [CPack Debian package architecture is now detected via `dpkg` instead of being hardcoded to `amd64`](https://github.com/PJK/libcbor/pull/394)
- BUILD BREAKING: [Remove deprecated `CBOR_CUSTOM_ALLOC` CMake option](https://github.com/PJK/libcbor/pull/402)
  - The option has been a no-op since 0.10.0. If your build passes `-DCBOR_CUSTOM_ALLOC=ON`, remove it.
- [Modernize CMake build: use `project(VERSION ...)`, replace `add_definitions()` with target-scoped `target_compile_definitions()`, remove redundant `include_directories()`](https://github.com/PJK/libcbor/pull/402)
- [Replace global `CMAKE_C_FLAGS` mutations with target-scoped `target_compile_options()` via an INTERFACE library, and simplify LTO configuration](https://github.com/PJK/libcbor/pull/403)
- [Fix Windows CI: propagate `_CRT_SECURE_NO_WARNINGS` to examples/tests, restrict LTO to Release builds, parallelize Windows CI build](https://github.com/PJK/libcbor/pull/404)
- [Add `cbor_map_get` for key-based map lookup with a caller-supplied equality function](https://github.com/PJK/libcbor/pull/409)
  - Signature: `cbor_map_get(map, key, eq)` — pass any equality predicate, e.g. `cbor_structurally_equal`
  - Parameterised equality allows type-specific comparators or custom data-model semantics without library changes
  - See also: #96
- [Add `cbor_structurally_equal` for encoding-level item comparison](https://github.com/PJK/libcbor/pull/408)
  - Compares two items structurally: encoding width, definite-vs-indefinite length, chunk boundaries, and map entry order all count
  - Runs in O(n) time in the encoded byte size with no additional allocations
  - See also: #96
- BREAKING: [Fix NaN encoding in `cbor_encode_half` to preserve sign and payload bits](https://github.com/PJK/libcbor/pull/412)
  - Previously, all NaN values were encoded as `0x7E00` (positive quiet NaN, zero payload). Now the sign bit and the top 10 mantissa bits are preserved in the half-precision encoding.
  - `_cbor_decode_half` now reconstructs the NaN bit pattern faithfully, enabling encode/decode round-trips. Previously it always returned the C `NAN` constant.
  - Very small normal floats that previously rounded to `+0` now round to `±0` depending on their sign.
  - Clients that relied on all NaNs normalising to `0x7E00` will see different output. See #215.

0.13.0 (2025-08-30)
---------------------

- [Fix `cbor_is_null`, `cbor_is_undef`, `cbor_is_bool` assertion failing on non-ctrl floats in debug mode](https://github.com/PJK/libcbor/issues/352) (bug discovered by <https://github.com/psturm-swift>)
- [Add an example for handling of CBOR Sequences](https://github.com/PJK/libcbor/pull/358)
- [Use C23/c2x if available](https://github.com/PJK/libcbor/pull/361)
  - libcbor remains C99 compatible
  - When the compiler does not support new standard, C99 will be used, so the change should be backwards compatible
- [Improved introduction documentation and examples](https://github.com/PJK/libcbor/pull/363)
- [Add cbor_copy_definite to turn indefinite items into definite equivalents](https://github.com/PJK/libcbor/pull/364/files) (proposed by Jacob Teplitsky)
- BUILD BREAKING: [Minimum CMake version set to 3.5](https://github.com/PJK/libcbor/pull/355) to [be compatible with CMake 4](https://github.com/eclipse-ecal/ecal/issues/2041) ([suggestion](https://github.com/PJK/libcbor/commit/1183292d4695300785b272532c1e02d68840e4b8#commitcomment-164507943) by <https://github.com/hnyman>)
  - See <https://repology.org/project/cmake/versions> for support; the vast majority of users should not be affected.

0.12.0 (2025-03-16)
---------------------

- BUILD BREAKING: [Respect `INTERPROCEDURAL_OPTIMIZATION` and use the default value](https://github.com/PJK/libcbor/issues/315)
- BREAKING: Changes to NaN encoding
  - [Fix NaN encoding on Windows](https://github.com/PJK/libcbor/issues/271)
  - [Fix NaN encoding on mips/mipsel](https://github.com/PJK/libcbor/issues/329)
  - [Signaling NaNs will from now on be encoded as canonical quiet NaNs](https://github.com/PJK/libcbor/pull/335). This was already the existing behavior for half-precision floats
  - Decoding is unchanged
  - Please note that this is an intermediate state and likely to be revisited (<https://github.com/PJK/libcbor/issues/336>)
- [Make build compatible with CMake FetchContent](https://github.com/PJK/libcbor/pull/341) (by [Jan200101](https://github.com/Jan200101))
- [Support Bzlmod for Bazel builds](https://github.com/PJK/libcbor/pull/340)
  - This should significantly simplify including libcbor as a dependency/module in Bazel projects, see <https://bazel.build/external/migration>
- Code quality improvements
  - [Fix compiler pragmas](https://github.com/PJK/libcbor/pull/347) (by [brooksdavis](https://github.com/brooksdavis))
  - [Fix code style issues](https://github.com/PJK/libcbor/pull/321)
- [Fixed bug in cbor2cjson example](https://github.com/PJK/libcbor/pull/338) (by [whitehse](https://github.com/whitehse))

0.11.0 (2024-02-04)
---------------------

- [Updated documentation to refer to RFC 8949](https://github.com/PJK/libcbor/issues/269)
- Improvements to `cbor_describe`
  - [Bytestring data will now be printed as well](https://github.com/PJK/libcbor/pull/281) by [akallabeth](https://github.com/akallabeth)
  - [Formatting consistency and clarity improvements](https://github.com/PJK/libcbor/pull/285)
- [Fix `cbor_string_set_handle` not setting the codepoint count](https://github.com/PJK/libcbor/pull/286)
- BREAKING: [`cbor_load` will no longer fail on input strings that are well-formed but not valid UTF-8](https://github.com/PJK/libcbor/pull/286)
  - If you were relying on the validation, please check the result using `cbor_string_codepoint_count` instead
- BREAKING: [All decoders like `cbor_load` and `cbor_stream_decode` will accept all well-formed tag values](https://github.com/PJK/libcbor/pull/308) (bug discovered by [dskern-github](https://github.com/dskern-github))
  - Previously, decoding of certain values would fail with `CBOR_ERR_MALFORMATED` or `CBOR_DECODER_ERROR`
  - This also makes decoding symmetrical with serialization, which already accepts all values

0.10.2 (2023-01-31)
---------------------

- [Fixed minor test bug causing failures for x86 Linux](https://github.com/PJK/libcbor/pull/266) (discovered by [trofi](https://github.com/PJK/libcbor/issues/263))
  - Actual libcbor functionality not affected, bug was in the test suite
- [Made tests platform-independent](https://github.com/PJK/libcbor/pull/272)

0.10.1 (2022-12-30)
---------------------

- [Fix a regression in `cbor_serialize_alloc` that caused serialization of zero-length strings and bytestrings or byte/strings with zero-length chunks to fail](https://github.com/PJK/libcbor/pull/260) (discovered by [martelletto](https://github.com/martelletto))

0.10.0 (2022-12-29)
---------------------

- Make the buffer_size optional in `cbor_serialize_alloc` [[#205]](https://github.com/PJK/libcbor/pull/205) (by [hughsie](https://github.com/hughsie))
- BREAKING: Improved half-float encoding for denormalized numbers. [[#208]](https://github.com/PJK/libcbor/pull/208) (by [ranvis](https://github.com/ranvis))
  - Denormalized half-floats will now preserve data in the mantissa
  - Note: Half-float NaNs still lose data (<https://github.com/PJK/libcbor/issues/215>)
- BUILD BREAKING: Minimum CMake version is 3.0 [[#201]](https://github.com/PJK/libcbor/pull/201) (by [thewtex@](https://github.com/thewtex))
  - See <https://repology.org/project/cmake/versions> for support; the vast majority of users should not be affected.
- Fix a potential memory leak when the allocator fails during array or map decoding [[#224]](https://github.com/PJK/libcbor/pull/224) (by [James-ZHANG](https://github.com/James-ZHANG))
- [Fix a memory leak when the allocator fails when adding chunks to indefinite bytestrings.](https://github.com/PJK/libcbor/pull/242) ([discovered](https://github.com/PJK/libcbor/pull/228) by [James-ZHANG](https://github.com/James-ZHANG))
- [Fix a memory leak when the allocator fails when adding chunks to indefinite strings](https://github.com/PJK/libcbor/pull/246)
- Potentially BUILD BREAKING: [Add nodiscard attributes to most functions](https://github.com/PJK/libcbor/pull/248)
  - **Warning**: This may cause new build warnings and (in rare cases, depending on your configuration) errors
- BREAKING: [Fix `cbor_copy` leaking memory and creating invalid items when the allocator fails](https://github.com/PJK/libcbor/pull/249).
  - Previously, the failures were not handled in the interface. Now, `cbor_copy` may return `NULL` upon failure; clients should check the return value
- [Fix `cbor_build_tag` illegal memory behavior when the allocator fails](https://github.com/PJK/libcbor/pull/249)
- [Add a new `cbor_serialized_size` API](https://github.com/PJK/libcbor/pull/250)
- [Reworked `cbor_serialize_alloc` to allocate the exact amount of memory necessary upfront](https://github.com/PJK/libcbor/pull/251)
  - This should significantly speed up `cbor_serialize_alloc` for large items by avoiding multiple reallocation iterations
  - Clients should not use the return value of `cbor_serialize_alloc`. It may be removed in the future.
- BUILD BREAKING: [Deprecate CBOR_CUSTOM_ALLOC](https://github.com/PJK/libcbor/pull/237)
  - `cbor_set_allocs` will always be enabled from now on
  - Note: The flag will be kept as a no-op triggering a warning when used for one version and then removed completely

0.9.0 (2021-11-14)
---------------------

- Improved pkg-config paths handling [[#164]](https://github.com/PJK/libcbor/pull/164) (by [jtojnar@](https://github.com/jtojnar))
- Use explicit math.h linkage [[#170]](https://github.com/PJK/libcbor/pull/170)
- BREAKING: Fixed handling of items that exceed the host size_t range [[#186]](https://github.com/PJK/libcbor/pull/186hg)  
  - Callbacks for bytestrings, strings, arrays, and maps use uint64_t instead of size_t to allow handling of large items that exceed size_t even if size_t < uint64_t
  - cbor_decode explicitly checks size to avoid overflows (previously broken, potentially resulting in erroneous decoding on affected systems)
  - The change should be a noop for 64b systems
- Added a [Bazel](https://bazel.build/) build example [[#196]](https://github.com/PJK/libcbor/pull/196) (by [andyjgf@](https://github.com/andyjgf))

0.8.0 (2020-09-20)
---------------------

- BUILD BREAKING: Use BUILD_SHARED_LIBS to determine how to build libraries (fixed Windows linkage) [[#148]](https://github.com/PJK/libcbor/pull/148) (by [intelligide@](https://github.com/intelligide))
- BREAKING: Fix `cbor_tag_item` not increasing the reference count on the tagged item reference it returns [[Fixes #109](https://github.com/PJK/libcbor/issues/109)] (discovered bt [JohnGilmour](https://github.com/JohnGilmour))
  - If you have previously relied on the broken behavior, you can use `cbor_move` to emulate as long as the returned handle is an "rvalue"
- BREAKING: [`CBOR_DECODER_EBUFFER` removed from `cbor_decoder_status`](https://github.com/PJK/libcbor/pull/156)
  - `cbor_stream_decode` will set `CBOR_DECODER_NEDATA` instead if the input buffer is empty
- [Fix `cbor_stream_decode`](https://github.com/PJK/libcbor/pull/156) to set `cbor_decoder_result.required` to the minimum number of input bytes necessary to receive the next callback (as long as at least one byte was passed) (discovered by [woefulwabbit](https://github.com/woefulwabbit))
- Fixed several minor manpage issues [[#159]](https://github.com/PJK/libcbor/pull/159) (discovered by [kloczek@](https://github.com/kloczek))

0.7.0 (2020-04-25)
---------------------

- Fix bad encoding of NaN half-floats [[Fixes #53]](https://github.com/PJK/libcbor/issues/53) (discovered by [BSipos-RKF](https://github.com/BSipos-RKF))
  - **Warning**: Previous versions encoded NaNs as `0xf9e700` instead of `0xf97e00`; if you rely on the broken behavior, this will be a breaking change
- Fix potentially bad encoding of negative half-float with exponent < -14 [[Fixes #112]](https://github.com/PJK/libcbor/issues/112) (discovered by [yami36](https://github.com/yami36))
- BREAKING: Improved bool support [[Fixes #63]](https://github.com/PJK/libcbor/issues/63)
  - Rename `cbor_ctrl_is_bool` to `cbor_get_bool` and fix the behavior
  - Add `cbor_set_bool`
- Fix memory_allocation_test breaking the build without CBOR_CUSTOM_ALLOC [[Fixes #128]](https://github.com/PJK/libcbor/issues/128) (by [panlinux](https://github.com/panlinux))
- [Fix a potential build issue where cJSON includes may be misconfigured](https://github.com/PJK/libcbor/pull/132)
- Breaking: [Add a limit on the size of the decoding context stack](https://github.com/PJK/libcbor/pull/138) (by [James-ZHANG](https://github.com/James-ZHANG))
  - If your usecase requires parsing very deeply nested structures, you might need to increase the default 2k limit via `CBOR_MAX_STACK_SIZE`
- Enable LTO/IPO based on [CheckIPOSupported](https://cmake.org/cmake/help/latest/module/CheckIPOSupported.html#module:CheckIPOSupported) [[#143]](https://github.com/PJK/libcbor/pull/143) (by [xanderlent](https://github.com/xanderlent))
  - If you rely on LTO being enabled and use CMake version older than 3.9, you will need to re-enable it manually or upgrade your CMake

0.6.1 (2020-03-26)
---------------------

- [Fix bad shared library version number](https://github.com/PJK/libcbor/pull/131)
  - **Warning**: Shared library built from the 0.6.0 release is erroneously marked as version "0.6.0", which makes it incompatible with future releases *including the v0.6.X line* even though they may be compatible API/ABI-wise. Refer to the documentation for the new SO versioning scheme.

0.6.0 (2020-03-15)
---------------------

- Correctly set .so version [[Fixes #52]](https://github.com/PJK/libcbor/issues/52).
  - **Warning**: All previous releases will be identified as 0.0 by the linker.
- Fix & prevent heap overflow error in example code [[#74]](https://github.com/PJK/libcbor/pull/74) [[#76]](https://github.com/PJK/libcbor/pull/76) (by @nevun)
- Correctly set OSX dynamic library version [[Fixes #75]](https://github.com/PJK/libcbor/issues/75)
- [Fix misplaced 0xFF bytes in maps possibly causing memory corruption](https://github.com/PJK/libcbor/pull/82)
- BREAKING: Fix handling & cleanup of failed memory allocation in constructor
  and builder helper functions [[Fixes #84]](https://github.com/PJK/libcbor/issues/84)
  - All cbor_new_*and cbor_build_* functions will now explicitly return NULL when memory allocation fails
  - It is up to the client to handle such cases
- Globally enforced code style [[Fixes #83]](https://github.com/PJK/libcbor/issues/83)
- Fix issue possible memory corruption bug on repeated
  cbor_(byte)string_add_chunk calls with intermittently failing realloc calls
- Fix possibly misaligned reads and writes when endian.h is uses or when
  running on a big-endian machine [[Fixes #99](https://github.com/PJK/libcbor/issues/99), [#100](https://github.com/PJK/libcbor/issues/100)]
- [Improved CI setup with Travis-native arm64 support](https://github.com/PJK/libcbor/pull/116)
- [Docs migrated to Sphinx 2.4 and Python3](https://github.com/PJK/libcbor/pull/117)

0.5.0 (2017-02-06)
---------------------

- Remove cmocka from the subtree (always rely on system or user-provided version)
- Windows CI
- Only build tests if explicitly enabled (`-DWITH_TESTS=ON`)
- Fixed static header declarations (by cedric-d)
- Improved documentation (by Michael Richardson)
- Improved `examples/readfile.c`
- Reworked (re)allocation to handle huge inputs and overflows in size_t [[Fixes #16]](https://github.com/PJK/libcbor/issues/16)
- Improvements to C++ linkage (corrected `cbor_empty_callbacks`, fixed `restrict` pointers) (by Dennis Bijwaard)
- Fixed Linux installation directory depending on architecture [[Fixes #34]](https://github.com/PJK/libcbor/issues/34) (by jvymazal)
- Improved 32-bit support [[Fixes #35]](https://github.com/PJK/libcbor/issues/35)
- Fixed MSVC compatibility [[Fixes #31]](https://github.com/PJK/libcbor/issues/31)
- Fixed and improved half-float encoding [[Fixes #5](https://github.com/PJK/libcbor/issues/5), [#11](https://github.com/PJK/libcbor/issues/11)]

0.4.0 (2015-12-25)
---------------------

Breaks build & header compatibility due to:

- Improved build configuration and feature check macros
- Endianness configuration fixes (by Erwin Kroon and David Grigsby)
- pkg-config compatibility (by Vincent Bernat)
- enable use of versioned SONAME (by Vincent Bernat)
- better fuzzer (wasn't random until now, ooops)

0.3.1 (2015-05-21)
---------------------

- documentation and comments improvements, mostly for the API reference

0.3.0 (2015-05-21)
---------------------

- Fixes, polishing, niceties across the code base
- Updated examples
- `cbor_copy`
- `cbor_build_negint8`, 16, 32, 64, matching asserts
- `cbor_build_stringn`
- `cbor_build_tag`
- `cbor_build_float2`, ...

0.2.1 (2015-05-17)
---------------------

- C99 support

0.2.0 (2015-05-17)
---------------------

- `cbor_ctrl_bool` -> `cbor_ctrl_is_bool`
- Added `cbor_array_allocated` & map equivalent
- Overhauled endianess conversion - ARM now works as expected
- 'sort.c' example added
- Significantly improved and doxyfied documentation

0.1.0 (2015-05-06)
---------------------

The initial release, yay!
