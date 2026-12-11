Compiling Attract-Mode (`attract-sdl3`)
---------------------------------------

`attract-sdl3` uses SDL3, native OpenGL 3.3+ (or OpenGL ES), FreeType 2, and
FFmpeg.  Legacy SFML 2, OpenAL, GLU, X11/Xrandr/Xinerama, and `gameswf`
dependencies are no longer used.

Build instructions are set out by operating system below:

Linux, FreeBSD:
---------------

These instructions assume that you have a **C++17**-capable compiler (`g++`, or
`clang++` on FreeBSD) and basic build utilities (`make`, `pkg-config` or
`pkgconf` on FreeBSD, `ar`) on your system.  On Debian or Ubuntu-based
distributions this means installing `build-essential` and `pkg-config`.

1. Install the following *development* libraries on your system:

   * Required:
      - SDL3 (`libsdl3` >= 3.2.0, built with Wayland and OpenGL support)
      - FreeType 2 (`freetype2`)
      - OpenGL (`libglvnd` / OpenGL and EGL, or `glesv2` and `egl` when
        building with `USE_GLES=1`)
      - Zlib (`zlib`)
      - Make and `pkg-config` (or `pkgconf` on FreeBSD)

   * Recommended / Optional:
      - FFmpeg libraries (required for video playback unless building with
        `NO_MOVIE=1`; FFmpeg >= 3.4 is required for `FE_HWACCEL_NVDEC=1` or
        `FE_HWACCEL_VAAPI=1`):
          * `libavformat`
          * `libavcodec`
          * `libavutil`
          * `libswscale`
          * `libswresample`
      - Fontconfig (`fontconfig`) — recommended for system font discovery
        (falls back to bundled `expat` if absent)
      - `libarchive` — for `.7z`, `.rar`, `.tar.gz`, and `.tar.bz2` archive
        support (falls back to bundled `miniz` if absent)
      - `libcurl` — for network info/artwork scraping (auto-detected via
        `pkg-config`)
      - `libdw`, `libbfd`, or `libdwarf` — for readable stack traces when
        building with `ENABLE_DEBUG_SYMBOLS=1` or `FE_DEBUG=1`

2. Clone or extract the `attract-sdl3` source to your system.

3. From the repository root directory, run:

           make

   Common build configuration flags that can be passed to `make` (or set in
   `attract.mk`):

   * `prefix=/usr` — Set the installation prefix (defaults to `/usr/local`).
     This sets `bindir` to `$(prefix)/bin` and `DATA_PATH` to
     `$(prefix)/share/attract/`.
   * `FE_HWACCEL_NVDEC=1` — Enable NVIDIA NVDEC hardware video decoding on
     Linux (requires FFmpeg >= 3.4).
   * `FE_HWACCEL_VAAPI=1` — Enable VA-API hardware video decoding on Linux
     (requires FFmpeg >= 3.4).
   * `NO_MOVIE=1` — Disable FFmpeg video/movie support.
   * `USE_GLES=1` — Build the OpenGL ES / EGL version for embedded systems
     such as Raspberry Pi or ODROID.
   * `USE_LIBCURL=1` — Enable `libcurl` network scraping (auto-detected by
     `Makefile` when `pkg-config --exists libcurl` succeeds).
   * `ENABLE_DEBUG_SYMBOLS=1` / `FE_DEBUG=1` — Build with debug symbols and
     debug compiler flags.

   For example, to build with VA-API hardware decoding for `/usr`:

           make prefix=/usr FE_HWACCEL_VAAPI=1

   This step creates the `attract` executable.

4. To install system-wide, run:

           sudo make install

   If you passed `prefix=/usr` (or `USE_GLES=1`) to `make`, pass the same
   flags to `make install`:

           sudo make prefix=/usr install

   By default (`prefix=/usr/local`), this copies the `attract` executable to
   `/usr/local/bin/` and default data to `/usr/local/share/attract/`.
   Packagers can also pass `DESTDIR=/path/to/staging`.

   For a single-user install on Linux or FreeBSD, copy the contents of the
   `config` directory from the source tree to `$HOME/.attract`.

   NOTE: The Makefile follows the GNU standards for installation directory
   variables: <https://www.gnu.org/prep/standards/html_node/Directory-Variables.html>.

macOS (OS X):
-------------

These instructions assume that you have Xcode Command Line Tools installed.

1. Install Homebrew (<https://brew.sh>).

2. Install the required Homebrew packages:

           brew update
           brew install pkg-config sdl3 freetype fontconfig ffmpeg libarchive

3. From the `attract-sdl3` source directory, run:

           make

   This step creates the `attract` executable.

4. To install system-wide:

           sudo make install

   This copies the `attract` executable to `/usr/local/bin/` and data to
   `/usr/local/share/attract/`.  For a single-user install, copy the contents
   of `config` to `$HOME/.attract`.

Windows (cross-compile):
------------------------

Windows binaries can be cross-compiled using MXE (<https://mxe.cc>) on Linux,
FreeBSD, or macOS.

1. Set up MXE following the MXE tutorial: <https://mxe.cc/#tutorial>.

2. Build the required MXE packages (`sdl3`, `freetype`, `ffmpeg`,
   `libarchive`, `curl`), for example for 64-bit Windows:

           make MXE_TARGETS='x86_64-w64-mingw32.static' sdl3 freetype ffmpeg libarchive curl

3. From the `attract-sdl3` source directory, run:

           make CROSS=1 TOOLCHAIN=x86_64-w64-mingw32.static WINDOWS_STATIC=1

   This step creates `attract.exe`.

4. Copy the contents of the `config` directory and `attract.exe` into the same
   directory on your Windows system.

Windows (native compile):
-------------------------

1. Install MSYS2 (<https://www.msys2.org/>) and update the environment from the
   MSYS2 shell:

           pacman -Syu

2. Install the required MinGW-w64 packages (64-bit example):

           pacman -S git mingw-w64-x86_64-toolchain make mingw-w64-x86_64-pkgconf mingw-w64-x86_64-sdl3 mingw-w64-x86_64-freetype mingw-w64-x86_64-ffmpeg mingw-w64-x86_64-libarchive mingw-w64-x86_64-curl

3. Build `attract-sdl3` from the MinGW64 shell:

           make

   To run the resulting `attract.exe`, ensure `C:\msys64\mingw64\bin` is in
   your `PATH` or copy the required `.dll` files alongside `attract.exe`.
