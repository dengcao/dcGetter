# =====================================================================
#  dcGetter - build system
#
#  make                 same as `make windows` on a Windows host
#  make windows         dcGetter.exe     32-bit, Windows XP .. 11
#  make windows64       dcGetter-x64.exe 64-bit
#  make linux           native Linux build
#  make cross           Linux amd64/arm64/mips64el/loongarch64
#  make check           verify the PE headers of the built exe
#  make dist            everything + checksums into dist/
#  make clean
#
#  IMPORTANT for the Windows build
#  -------------------------------
#  The 32-bit binary must link against msvcrt.dll (present since NT 4) and
#  NOT against the Universal CRT.  UCRT is a Windows 10 era component; a
#  binary importing api-ms-win-crt-*.dll simply cannot start on Windows XP.
#  Zig's bundled mingw uses UCRT, so an msvcrt-targeted mingw-w64 is used
#  instead.  `make check` verifies this automatically.
# =====================================================================

NAME     := dcGetter
VERSION  := 1.0.0
COMMON   := src/main.c src/dcg_util.c src/dcg_report.c src/dcg_wan.c
WIN_SRC  := $(COMMON) src/dcg_win32.c
LNX_SRC  := $(COMMON) src/dcg_linux.c
GUI_SRC  := src/dcg_gui.c src/dcg_i18n.c src/dcg_util.c src/dcg_report.c \
            src/dcg_win32.c src/dcg_wan.c

DIST     := dist
BUILDDIR := build

# --- Windows toolchains (msvcrt, XP .. 11 capable) --------------------
# Set MINGW32 / MINGW64 to the bin directory of an i686 / x86_64 mingw-w64
# that was built against msvcrt, NOT ucrt.  Windows-style drive paths are used
# on purpose: they work from cmd.exe, PowerShell and MSYS alike, whereas
# /c/... only resolves inside MSYS.
ifeq ($(origin MINGW32), undefined)
  ifneq ($(wildcard C:/mingw32/mingw32/bin/windres.exe),)
    MINGW32 := C:/mingw32/mingw32/bin
  else ifneq ($(wildcard C:/mingw32/bin/windres.exe),)
    MINGW32 := C:/mingw32/bin
  else ifneq ($(wildcard /c/mingw32/mingw32/bin/windres.exe),)
    MINGW32 := /c/mingw32/mingw32/bin
  else
    MINGW32 := C:/mingw32/mingw32/bin
  endif
endif
ifeq ($(origin MINGW64), undefined)
  ifneq ($(wildcard C:/mingw64/bin/windres.exe),)
    MINGW64 := C:/mingw64/bin
  else ifneq ($(wildcard /c/mingw64/bin/windres.exe),)
    MINGW64 := /c/mingw64/bin
  else
    MINGW64 := C:/mingw64/bin
  endif
endif

# mingw32-make uses CreateProcess directly: the .exe suffix is required.
CC32    := $(MINGW32)/i686-w64-mingw32-gcc.exe
CC64    := $(MINGW64)/x86_64-w64-mingw32-gcc.exe
RC32    := $(MINGW32)/windres.exe
RC64    := $(MINGW64)/windres.exe
RES_SRC := windows/dcGetter.rc
RES_OBJ := build/dcGetter.res

# --- Linux toolchain -------------------------------------------------
ZIG     := $(shell command -v zig 2>/dev/null)
ifeq ($(ZIG),)
  HOSTCC := $(shell command -v gcc 2>/dev/null || command -v clang 2>/dev/null)
else
  HOSTCC := $(ZIG) cc
endif

WARN  := -Wall -Wextra -Wno-unused-parameter
OPT   := -O2
STD   := -std=c99

# XP is subsystem 5.1.  Anything newer and the loader refuses to start it.
PE_XP := -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1
WIN_LIBS := -lws2_32 -liphlpapi -lole32 -lwininet
# GUI build additionally needs GDI/USER/ComDlg/Shell (all present on XP).
GUI_LIBS := -lgdi32 -luser32 -lcomdlg32 -lshell32
WIN_DEFS := -D_WIN32_WINNT=0x0600 -DWINVER=0x0600 -D_WIN32_IE=0x0600
# Keep printf semantics identical to what msvcrt actually executes.
WIN_DEFS += -D__USE_MINGW_ANSI_STDIO=0

# ---------------------------------------------------------------- windows
# The .res carries the version information and the application manifest.
# windres needs --output-format=coff, otherwise the result is an ld script
# that the linker rejects with "file format not recognized".
$(RES_OBJ): $(RES_SRC) windows/dcGetter.manifest | $(DIST)
	@mkdir -p build
	$(RC32) --output-format=coff -I windows -i $(RES_SRC) -o $@

windows: $(RES_OBJ) | $(DIST)
	@test -x "$(CC32)" || (echo "missing $(CC32) - set MINGW32=/path/to/mingw32/bin"; exit 1)
	@echo ">> windows/x86  (msvcrt, subsystem 5.1 -> XP .. 11)"
	$(CC32) $(STD) $(OPT) $(WARN) -m32 $(WIN_DEFS) \
	    -o $(DIST)/$(NAME).exe $(WIN_SRC) $(RES_OBJ) $(WIN_LIBS) $(PE_XP) \
	    -Wl,--subsystem,console -static-libgcc
	@python tools/pe_check.py $(DIST)/$(NAME).exe
	@echo ">> windows/x86  graphical build"
	$(CC32) $(STD) $(OPT) $(WARN) -m32 -municode $(WIN_DEFS) \
	    -o $(DIST)/$(NAME)-gui.exe $(GUI_SRC) $(RES_OBJ) \
	    $(GUI_LIBS) $(WIN_LIBS) $(PE_XP) \
	    -Wl,--subsystem,windows -static-libgcc
	@python tools/pe_check.py $(DIST)/$(NAME)-gui.exe
	@echo "   -> $(DIST)/$(NAME).exe"
	@echo "   -> $(DIST)/$(NAME)-gui.exe"

windows64: | $(DIST)
	@test -x "$(CC64)" || (echo "missing $(CC64) - set MINGW64=/path/to/mingw64/bin"; exit 1)
	@echo ">> windows/x64  (msvcrt, subsystem 5.1)"
	@mkdir -p build
	$(RC64) --output-format=coff -I windows -i $(RES_SRC) -o build/dcGetter64.res
	$(CC64) $(STD) $(OPT) $(WARN) $(WIN_DEFS) \
	    -o $(DIST)/$(NAME)-x64.exe $(WIN_SRC) build/dcGetter64.res \
	    $(WIN_LIBS) $(PE_XP) -Wl,--subsystem,console -static-libgcc
	@python tools/pe_check.py $(DIST)/$(NAME)-x64.exe
	@echo "   -> $(DIST)/$(NAME)-x64.exe"

# ------------------------------------------------------------------ linux
linux: | $(DIST)
	@echo ">> linux native"
	$(HOSTCC) $(STD) $(OPT) $(WARN) -o $(DIST)/$(NAME) $(LNX_SRC)
	@echo "   -> $(DIST)/$(NAME)"

cross: | $(DIST)
	@test -n "$(ZIG)" || (echo "cross builds need zig: https://ziglang.org/download/"; exit 1)
	@echo ">> linux cross builds"
	$(ZIG) cc $(STD) $(OPT) -target x86_64-linux-musl       -o $(DIST)/$(NAME)-linux-amd64        $(LNX_SRC)
	$(ZIG) cc $(STD) $(OPT) -target aarch64-linux-musl      -o $(DIST)/$(NAME)-linux-arm64        $(LNX_SRC)
	@# zig supplies no musl libc for the default N64 ABI, and the gnuabi64
	@# build is dynamically linked against /lib64/ld.so.1, which most Loongson
	@# Kylin / UOS installs do not provide.  muslabi64 is the only combination
	@# that yields a genuinely static, self-contained binary here.
	$(ZIG) cc $(STD) $(OPT) -target mips64el-linux-muslabi64 -o $(DIST)/$(NAME)-linux-mips64el    $(LNX_SRC)
	$(ZIG) cc $(STD) $(OPT) -target loongarch64-linux-musl  -o $(DIST)/$(NAME)-linux-loongarch64  $(LNX_SRC)

# ------------------------------------------------------------------- misc
check: | $(DIST)
	@python tools/pe_check.py $(DIST)/$(NAME).exe

dist-all: windows windows64 cross
	@cd $(DIST) && sha256sum * > SHA256SUMS.txt 2>/dev/null || true
	@ls -l $(DIST)

$(DIST) $(BUILDDIR):
	@mkdir -p $@

clean:
	@rm -rf $(DIST) build

.PHONY: windows windows64 linux cross all check dist-all clean
