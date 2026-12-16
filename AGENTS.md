# AGENTS.md

See [CONTRIBUTING.md](CONTRIBUTING.md) for PR, style, Doxygen, and licensing guidelines, and [doc/source/development.rst](doc/source/development.rst) for project goals and non-goals.

## Structure & Pointers

- `src/` — Public API in `cbor.h` and `cbor/`; private helpers in `cbor/internal/`. Register new `.c` files in `src/CMakeLists.txt` and new public headers in `BUILD`.
- `test/` — Unit and linkage tests; see `test/CMakeLists.txt` and `doc/source/tests.rst`.
- **Build & CI**: Use `CMakeLists.txt`, `.circleci/config.yml`, `.github/workflows/`, and `bench/README.md` as the source of truth for build options, test/memcheck/sanitizer invocations, formatting, static checks, REUSE checks, and performance benchmarks.

## Conventions

- **Portability & deps**: Stick to portable standard C with zero runtime dependencies (no `-lm`); the library must build without a C++ compiler.
- **Memory & untrusted input**: Use `_cbor_malloc` / `_cbor_realloc` / `_cbor_free` (never raw `malloc`/`realloc`/`free`), handle OOM without leaks, do not allocate zero-byte buffers for empty items (`NULL` is valid for empty handles), and guard against integer overflows and unbounded call-stack recursion.
- **Assertions**: Use `CBOR_ASSERT` (see `src/cbor/common.h`), not raw `assert`, so tests can disable assertions when exercising invalid inputs.
- **API & visibility**: Mark public symbols `CBOR_EXPORT` (and `_CBOR_NODISCARD` where return values matter), keep public headers `extern "C"`-safe, and prefix internal-only helpers with `_cbor_` without exporting them.

## Changelog

- Follow [CONTRIBUTING.md](CONTRIBUTING.md) on when to add an entry.
- Keep entries **brief** and match the existing format and template in [CHANGELOG.md](CHANGELOG.md): concise imperative bullets, with short sub-bullets only when essential for user-facing behavior or migration notes.
