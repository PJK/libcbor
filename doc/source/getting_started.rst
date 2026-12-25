Getting started
==========================

Pre-built Linux packages are available in most mainstream distributions

**Ubuntu, Debian, etc.**:

.. code-block:: bash

    apt-get install libcbor-dev

**Fedora**:

.. code-block:: bash

    yum install libcbor-devel

**openSUSE**:

.. code-block:: bash

    zypper install libcbor-devel


**OS X** users can use `Homebrew <http://brew.sh/>`_:

.. code-block:: bash

    brew install libcbor

For other platforms, you will need to compile it from source.

Building & installing libcbor
------------------------------

Prerequisites:
 - C99 compiler
 - CMake_ 3.5 or newer (might also be called ``cmakesetup``, ``cmake-gui`` or ``ccmake`` depending on the installed version and system)
 - C build system CMake can target (make, Apple Xcode, MinGW, ...)

A C++ compiler is also required when building the optional test suite or using
CMake older than 3.12 (whose ``GenerateExportHeader`` module requires C++).

.. _CMake: http://cmake.org/

**Configuration options**

A handful of configuration flags can be passed to `cmake`. The following table lists libcbor compile-time directives and several important generic flags.

.. list-table::
   :header-rows: 1

   * - Option
     - Meaning
     - Default
     - Possible values
   * - ``CMAKE_C_COMPILER``
     - C compiler to use
     - ``cc``
     - ``gcc``, ``clang``, ``clang-3.5``, ...
   * - ``CMAKE_INSTALL_PREFIX``
     - Installation prefix
     - System-dependent
     - ``/usr/local/lib``, ...
   * - ``CMAKE_INTERPROCEDURAL_OPTIMIZATION``
     - Enable LTO (if supported)
     - System-dependent
     - ``ON``, ``OFF``
   * - ``BUILD_SHARED_LIBS``
     - Build as a shared library
     - ``OFF``
     - ``ON``, ``OFF``
   * - ``WITH_TESTS``
     - Build unit tests (requires CMocka and a C++ compiler; see :doc:`development`)
     - ``OFF``
     - ``ON``, ``OFF``
   * - ``WITH_EXAMPLES``
     - Build examples
     - ``ON``
     - ``ON``, ``OFF``
   * - ``WITH_BENCHMARKS``
     - Build the benchmark harness in ``bench/`` (POSIX only; see `bench/README.md <https://github.com/PJK/libcbor/blob/master/bench/README.md>`_)
     - ``OFF``
     - ``ON``, ``OFF``
   * - ``COVERAGE``
     - Generate test coverage instrumentation
     - ``OFF``
     - ``ON``, ``OFF``
   * - ``SANITIZE``
     - Enable AddressSanitizer and compatible sanitizers in Debug builds
     - ``ON``
     - ``ON``, ``OFF``
   * - ``CBOR_WALKER_INLINE_STACK_SIZE``
     - Inline stack frames for iterative tree walkers (internal tuning option, not public API; higher values favor deeper structures at the cost of larger stack frames)
     - ``16``
     - Positive integers

The following options are **test-only**: they only affect test behaviour and have no effect on the library itself. They require ``WITH_TESTS=ON``.

.. list-table::
   :header-rows: 1

   * - Option
     - Meaning
     - Default
     - Possible values
   * - ``HUGE_FUZZ``
     - Run the :doc:`fuzz test </tests>` against 8 GB of data instead of the default smaller corpus. Slow; only useful for release validation.
     - ``OFF``
     - ``ON``, ``OFF``
   * - ``PRINT_FUZZ``
     - Print each input processed by the fuzz test to stdout. Only useful for fuzz test debugging.
     - ``OFF``
     - ``ON``, ``OFF``


The following configuration options will also be defined as macros [#]_ in ``<cbor/common.h>`` and can therefore be used in client code:

.. list-table::
   :header-rows: 1

   * - Option
     - Meaning
     - Default
     - Possible values
   * - ``CBOR_PRETTY_PRINTER``
     - Include a pretty-printing routine
     - ``ON``
     - ``ON``, ``OFF``
   * - ``CBOR_BUFFER_GROWTH``
     - Factor for buffer growth & shrinking
     - ``2``
     - Decimals > 1
   * - ``CBOR_MAX_STACK_SIZE``
     - Maximum container and tag nesting depth accepted by :func:`cbor_load`
     - ``2048``
     - Positive integers
   * - ``CBOR_MAX_UNCHECKED_DECLARED_SIZE``
     - Largest array or map size that ``cbor_load`` preallocates without checking the input. Large values bring back preallocation unbounded by the input size, up to this many slots per open container
     - ``16``
     - Integers >= 0


.. [#] ``ON`` & ``OFF`` will be translated to ``1`` and ``0`` using `cmakedefine <https://cmake.org/cmake/help/v3.2/command/configure_file.html?highlight=cmakedefine>`_.

If you want to pass other custom configuration options, please refer to `<http://www.cmake.org/Wiki/CMake_Useful_Variables>`_.

.. note::
    When ``CMAKE_INTERPROCEDURAL_OPTIMIZATION`` is enabled, the generated static library (`libcbor.a`) should be used with an LTO-enabled linker downstream. On LLVM toolchains without bitcode embedding (`-fembed-bitcode`), the archive will contain LLVM IR only and linking without LTO  `will not work <https://github.com/PJK/libcbor/issues/372>`_. 

.. note::
    Custom allocators are always enabled. The ``CBOR_CUSTOM_ALLOC`` build flag was `removed in 0.10.0 <https://github.com/PJK/libcbor/pull/237>`_.

**Building using make**

CMake will generate a Makefile and other configuration files for the build. As a rule of thumb, you should configure the
build *outside of the source tree* in order to keep different configurations isolated. If you are unsure where to
execute the build, just use a temporary directory:

.. code-block:: bash

  cd $(mktemp -d /tmp/cbor_build.XXXX)

Now, assuming you are in the directory where you want to build, build libcbor as a **static library**:

.. code-block:: bash

  cmake -DCMAKE_BUILD_TYPE=Release path_to_libcbor_dir
  make cbor

... or as a **dynamic library**:

.. code-block:: bash

  cmake -DCMAKE_BUILD_TYPE=Release  -DBUILD_SHARED_LIBS=ON path_to_libcbor_dir
  make cbor

To install locally:

.. code-block:: bash

  make install

Root permissions are required on most systems when using the default installation prefix.


**Portability**

libcbor is highly portable and works on both little- and big-endian systems regardless of the operating system. After building
on an exotic platform, you might wish to verify the result by running the :doc:`test suite </tests>`. If you encounter any problems, please
report them to the `issue tracker <https://github.com/PJK/libcbor/issues>`_.

libcbor is known to successfully work on ARM Android devices. Cross-compilation is possible with ``arm-linux-gnueabi-gcc``.


Linking with libcbor
---------------------

If your include and linker paths include the directories to which libcbor has been installed, compiling programs that uses libcbor requires
no extra considerations.

You can verify that everything has been set up properly by creating a file with the following contents

.. code-block:: c

    #include <cbor.h>
    #include <stdio.h>

    int main(int argc, char * argv[])
    {
        printf("Hello from libcbor %s\n", CBOR_VERSION);
    }


and compiling it

.. code-block:: bash

    cc hello_cbor.c -lcbor -o hello_cbor


libcbor also comes with `pkg-config <https://wiki.freedesktop.org/www/Software/pkg-config/>`_ support. If you install libcbor with a custom prefix, you can use pkg-config to resolve the headers and objects:

.. code-block:: bash

    cc $(pkg-config --cflags libcbor) hello_cbor.c $(pkg-config --libs libcbor) -o hello_cbor


**A note on linkage**

libcbor is primarily intended to be linked statically. The shared library versioning scheme generally follows `SemVer <https://semver.org/>`_, but is irregular for the 0.X.Y development branch for historical reasons. The following version identifiers are used as a part of the SONAME (Linux) or the dylib `"Compatibility version" <https://developer.apple.com/library/archive/documentation/DeveloperTools/Conceptual/DynamicLibraries/100-Articles/CreatingDynamicLibraries.html>`_ (OS X):

  - 0.Y for the 0.Y.Z branch. Patches are backwards compatible, minor releases are generally not and require re-compilation of any dependent code.
  - X for the X.Y.Z stable versions starting 1.X.Y. All minor release of the major version are backwards compatible.

.. warning:: Please note that releases up to and including v0.6.0 `may export misleading .so/.dylib version number <https://github.com/PJK/libcbor/issues/52>`_.


Troubleshooting
---------------------

**cbor.h not found**: The headers directory is probably not in your include path. First, verify the installation
location by checking the installation log. If you used make, it will look something like

.. code-block:: text

    ...
    -- Installing: /usr/local/include/cbor
    -- Installing: /usr/local/include/cbor/callbacks.h
    -- Installing: /usr/local/include/cbor/encoding.h
    ...

Make sure that ``CMAKE_INSTALL_PREFIX`` (if you provided it) was correct. Including the path during compilation should suffice, e.g.:

.. code-block:: bash

    cc -I/usr/local/include hello_cbor.c -lcbor -o hello_cbor


**cannot find -lcbor during linking**: Most likely the same problem as before. Include the installation directory in the
linker shared path using ``-R``, e.g.:

.. code-block:: bash

    cc -Wl,-rpath,/usr/local/lib -lcbor -o hello_cbor

**shared library missing during execution**: Verify the linkage using ``ldd``, ``otool``, or similar and adjust the compilation directives accordingly:

.. code-block:: text

    ⇒  ldd hello_cbor
        linux-vdso.so.1 =>  (0x00007ffe85585000)
        libcbor.so => /usr/local/lib/libcbor.so (0x00007f9af69da000)
        libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6 (0x00007f9af65eb000)
        /lib64/ld-linux-x86-64.so.2 (0x00007f9af6be9000)

**compilation failed**: If your compiler supports C99 yet the compilation has failed, please report the issue to the `issue tracker <https://github.com/PJK/libcbor/issues>`_.
