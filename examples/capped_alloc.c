/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <stdlib.h>
#include "cbor.h"

/*
 * Illustrates how to use cbor_set_allocs to cap the memory that cbor_load
 * may consume when parsing untrusted data.
 *
 * cbor_load uses memory proportional to the size of its input, but decoded
 * items take several times more memory than their encoding. Installing a
 * capping malloc via cbor_set_allocs puts an absolute limit on it: cbor_load
 * returns CBOR_ERR_MEMERROR once the limit is reached.
 *
 * Usage: ./capped_alloc [input file]
 * Example: ./capped_alloc examples/data/nested_array.cbor
 */

/*
 * Total memory budget for all libcbor allocations combined. Adjust to suit
 * your application and expected input size.
 *
 * Note: this global counter is not thread-safe. If you use libcbor from
 * multiple threads, guard it with a mutex or use a per-thread budget.
 */
#define MAX_TOTAL_SIZE (8 * 1024 * 1024) /* 8 MiB */

static size_t allocated_bytes = 0;

/*
 * Bytes still available in the budget.
 *
 * The subtraction has to saturate: a request is checked against the budget
 * before it is made, but charged at the size the allocator actually reserved,
 * which may be rounded up. One admitted allocation whose rounding slack is
 * larger than the remaining budget therefore leaves allocated_bytes above
 * MAX_TOTAL_SIZE, and a plain MAX_TOTAL_SIZE - allocated_bytes would wrap
 * around to a huge value, lifting the cap for the rest of the program.
 */
static size_t budget_left(void) {
  if (allocated_bytes >= MAX_TOTAL_SIZE) return 0;
  return MAX_TOTAL_SIZE - allocated_bytes;
}

/*
 * To accurately track current live bytes we need to know the size of each
 * allocation when it is freed or reallocated. The C standard does not expose
 * this, but most platforms provide a non-standard query:
 *
 *   macOS / BSD : malloc_size()        <malloc/malloc.h>
 *   Linux/glibc : malloc_usable_size() <malloc.h>
 *   Windows     : _msize()             <malloc.h>
 *
 * When available, capping_free() subtracts the freed bytes and
 * capping_realloc() correctly accounts for the old allocation, so
 * allocated_bytes tracks current live bytes.
 *
 * Without any of the above we fall back to a conservative approximation:
 * the budget only grows (frees are not subtracted and realloc adds the new
 * size on top), so allocated_bytes over-counts. cbor_load may fail sooner
 * than strictly necessary, but the cap is always respected.
 */
#if defined(__APPLE__)
#include <malloc/malloc.h>
#define ALLOC_SIZE(ptr) malloc_size(ptr)
#elif defined(__linux__) && defined(__GLIBC__)
#include <malloc.h>
#define ALLOC_SIZE(ptr) malloc_usable_size(ptr)
#elif defined(_WIN32)
#include <malloc.h>
#define ALLOC_SIZE(ptr) _msize(ptr)
#endif

#ifdef ALLOC_SIZE

static void* capping_malloc(size_t size) {
  if (size > budget_left()) return NULL;
  void* ptr = malloc(size);
  if (ptr != NULL) allocated_bytes += ALLOC_SIZE(ptr);
  return ptr;
}

static void* capping_realloc(void* ptr, size_t size) {
  size_t old_size = ptr != NULL ? ALLOC_SIZE(ptr) : 0;
  if (size > budget_left() + old_size) return NULL;
  void* new_ptr = realloc(ptr, size);
  if (new_ptr != NULL) {
    allocated_bytes -= old_size;
    allocated_bytes += ALLOC_SIZE(new_ptr);
  }
  return new_ptr;
}

static void capping_free(void* ptr) {
  if (ptr != NULL) allocated_bytes -= ALLOC_SIZE(ptr);
  free(ptr);
}

#else /* ALLOC_SIZE not available: conservative peak-usage counter */

static void* capping_malloc(size_t size) {
  if (size > budget_left()) return NULL;
  void* ptr = malloc(size);
  if (ptr != NULL) allocated_bytes += size;
  return ptr;
}

static void* capping_realloc(void* ptr, size_t size) {
  if (size > budget_left()) return NULL;
  void* new_ptr = realloc(ptr, size);
  if (new_ptr != NULL) allocated_bytes += size;
  return new_ptr;
}

static void capping_free(void* ptr) { free(ptr); }

#endif /* ALLOC_SIZE */

void usage(void) {
  printf("Usage: capped_alloc [input file]\n");
  exit(1);
}

int main(int argc, char* argv[]) {
  if (argc != 2) usage();

  /* Install the capping allocator before any cbor_load calls. */
  cbor_set_allocs(capping_malloc, capping_realloc, capping_free);

  FILE* f = fopen(argv[1], "rb");
  if (f == NULL) usage();
  fseek(f, 0, SEEK_END);
  size_t length = (size_t)ftell(f);
  fseek(f, 0, SEEK_SET);

  /* Read the raw input with the system malloc -- the cap applies to
   * libcbor's internal allocations, not to our own buffer. */
  unsigned char* buffer = malloc(length);
  if (buffer == NULL || fread(buffer, length, 1, f) != 1) {
    fprintf(stderr, "Failed to read input\n");
    exit(1);
  }
  fclose(f);

  struct cbor_load_result result;
  cbor_item_t* item = cbor_load(buffer, length, &result);
  free(buffer);

  if (result.error.code != CBOR_ERR_NONE) {
    fprintf(stderr,
            "Failed to decode CBOR near byte %zu: ", result.error.position);
    switch (result.error.code) {
      case CBOR_ERR_MEMERROR:
        fprintf(stderr,
                "allocation failed or exceeded the %d MiB total budget\n",
                MAX_TOTAL_SIZE / (1024 * 1024));
        break;
      case CBOR_ERR_NODATA:
        fprintf(stderr, "empty input\n");
        break;
      case CBOR_ERR_NOTENOUGHDATA:
        fprintf(stderr, "truncated input\n");
        break;
      case CBOR_ERR_MALFORMATED:
        fprintf(stderr, "malformed input\n");
        break;
      case CBOR_ERR_SYNTAXERROR:
        fprintf(stderr, "syntax error\n");
        break;
      case CBOR_ERR_NONE:
        break;
    }
    exit(1);
  }

  cbor_describe(item, stdout);
  fflush(stdout);
  cbor_decref(&item);
}
