/* TinyCC for the PC first-run game build on desktop Linux (x86-64): it only compiles the recompiled game into a
 * shared library with -nostdlib, so the paths below matter little (written by hand, after the android config). */

#define TCC_VERSION "0.9.28rc"

#define CC_NAME CC_gcc
#define GCC_MAJOR 0
#define GCC_MINOR 0

#if !(TCC_TARGET_I386 || TCC_TARGET_X86_64 || TCC_TARGET_ARM || TCC_TARGET_ARM64 || TCC_TARGET_RISCV64 || TCC_TARGET_C67)
#define TCC_TARGET_X86_64 1
#define CONFIG_NEW_DTAGS 1
#define CONFIG_DWARF_VERSION 4
#define CONFIG_TCC_SYSINCLUDEPATHS "{B}/include:/usr/include/x86_64-linux-gnu:/usr/include"
#define CONFIG_TCC_LIBPATHS "{B}:/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu:/usr/lib64:/lib64:/usr/lib"
#define CONFIG_TCC_CRTPREFIX "/usr/lib/x86_64-linux-gnu"
#define CONFIG_TCC_ELFINTERP "/lib64/ld-linux-x86-64.so.2"
#define CONFIG_TRIPLET "x86_64-linux-gnu"
#endif

#ifndef CONFIG_SYSROOT
#define CONFIG_SYSROOT ""
#endif
#ifndef CONFIG_TCCDIR
#define CONFIG_TCCDIR "/usr/lib/tcc"
#endif
#define CONFIG_TCC_PREDEFS 0
