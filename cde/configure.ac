dnl When changing the version below, also change the CDE_VERSION_* macros
dnl to match further below
AC_INIT([Common Desktop Environment],
        [2.5.3],
        [https://sourceforge.net/projects/cdesktopenv],
        [cde],
        [https://sourceforge.net/projects/cdesktopenv])
AC_CONFIG_HEADERS([include/cde_config.h])
AC_CONFIG_MACRO_DIRS([m4])
AM_INIT_AUTOMAKE([foreign subdir-objects no-define])

dnl global CDE versioning

CDE_VERSION_MAJOR=2
CDE_VERSION_MINOR=5
CDE_VERSION_MICRO=3
dnl this is blank for a release, or contains an alpha character to indicate a
dnl dev release.
CDE_VERSION_DEV=

AC_SUBST(CDE_VERSION_MAJOR)
AC_SUBST(CDE_VERSION_MINOR)
AC_SUBST(CDE_VERSION_MICRO)
AC_SUBST(CDE_VERSION_DEV)

dnl released in 2012, this should be sufficient
AC_PREREQ([2.69])

AC_CANONICAL_HOST
AC_CANONICAL_BUILD

dnl These must be up here for the compiler search list to actually work
AC_ARG_VAR([KSH93_CFLAGS],
    [C compiler flags for bundled ksh93 (default: initial CFLAGS)])

AC_PROG_CC([cc gcc clang])
dnl Preserve the caller's flags (or the compiler defaults) before CDE
dnl adds dependency include paths and other project-specific options.
dnl An explicitly empty KSH93_CFLAGS is a valid override.
AS_IF([test "${KSH93_CFLAGS+set}" != set], [KSH93_CFLAGS="$CFLAGS"])
AC_PROG_CXX([c++ g++ clang++])

dnl New and modernized code is C99.  Autoconf 2.70+ asks the compiler
dnl for C11 or C99 mode in AC_PROG_CC; with 2.69 ask for C99 here.
dnl Every compiler on the supported systems has a C99 mode: GCC 3+,
dnl Clang, Oracle Developer Studio 12+, IBM XL C 10+.
m4_version_prereq([2.70], [], [AC_PROG_CC_C99])
AC_MSG_CHECKING([whether the C compiler accepts C99])
AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define LOG(...) snprintf(buf, sizeof buf, __VA_ARGS__)
static inline int sum(const int *v, int n)
{
    int s = 0;
    for (int i = 0; i < n; i++)   // C99: loop declaration, // comment
        s += v[i];
    return s;
}
]], [[
    char buf[16];
    struct pt { int x, y; } p = { .y = 2, .x = 1 };
    int v[] = { p.x, p.y };
    bool ok = sum(v, 2) == 3;
    uint32_t u = UINT32_C(1);
    long long big = 1LL << 40;
    LOG("%d", (int) u);
    return !(ok && big > 0);
]])], [AC_MSG_RESULT([yes])],
    [AC_MSG_RESULT([no])
     AC_MSG_ERROR([a C99 compiler is required (set CC, e.g. CC="gcc -std=gnu99" or CC=c99)])])

LT_INIT
AC_PREFIX_DEFAULT(/usr/dt)


PKG_PROG_PKG_CONFIG

dnl SOURCE_DEFINES - start with CDE project default
SOURCE_CPP_DEFINES="-DANSICPP -DMULTIBYTE -DNLS16"

dnl CPP_COMPILER_FLAGS - CPP/C/C++ compiler flags
CPP_COMPILER_FLAGS=""

dnl CXX_COMPILER_FLAGS - C++ compiler flags
CXX_COMPILER_FLAGS=""

dnl C_COMPILER_FLAGS - C compiler flags
C_COMPILER_FLAGS=""


dnl These OS version checks are deprecated and should be replaced with
dnl feature checks where appropriate

build_linux=no
bsd=no
build_freebsd=no
build_openbsd=no
build_netbsd=no
build_solaris=no
build_aix=no

dnl locations of libs/includes if not in 'standard' places like on
dnl linux (/usr/...).  We build these up based on where X11 is, and
dnl other things as we go along.
EXTRA_LIBS=""
EXTRA_INCS=""

dnl Use Motif's advertised compiler interface when pkg-config metadata is
dnl available. Some Motif implementations expose dependencies such as Xft
dnl through their public headers. Keep the legacy library detection below
dnl for Motif implementations without pkg-config metadata and for CDE's
dnl existing linker ordering.
PKG_CHECK_MODULES([MOTIF], [motif],
    [CPP_COMPILER_FLAGS="${CPP_COMPILER_FLAGS} ${MOTIF_CFLAGS}"],
    [:])

# Platforms with native PAM support.
supports_pam=no

case "${build_os}" in
	linux*)
		build_linux=yes
                SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -D_POSIX_SOURCE \
-D_DEFAULT_SOURCE -D_BSD_SOURCE -D_SVID_SOURCE"
                supports_pam=yes
                 ;;
	freebsd*)
		build_freebsd=yes
		bsd=yes
                supports_pam=yes
                # fbsd needs the iconv plug to avoid conflict with libiconv
                # and libc implementations.  We prefer the libc impl.
                SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DLIBICONV_PLUG"
		;;
	openbsd*)
		build_openbsd=yes
		bsd=yes
		;;
	netbsd*)
		build_netbsd=yes
		bsd=yes
                supports_pam=yes
		;;
	solaris*|sun*)
		build_solaris=yes
		SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DSVR4 -D__EXTENSIONS__"
		;;
	aix*)
		build_aix=yes
		;;
esac

AM_CONDITIONAL([LINUX], [test "$build_linux" = "yes"])
AM_CONDITIONAL([BSD], [test "$bsd" = "yes"])
AM_CONDITIONAL([FREEBSD], [test "$build_freebsd" = "yes"])
AM_CONDITIONAL([OPENBSD], [test "$build_openbsd" = "yes"])
AM_CONDITIONAL([NETBSD], [test "$build_netbsd" = "yes"])
AM_CONDITIONAL([SOLARIS], [test "$build_solaris" = "yes"])
AM_CONDITIONAL([AIX], [test "$build_aix" = "yes"])

dnl set CSRG_BASED define for the BSD's.
if test "$bsd" = "yes"
then
        SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DCSRG_BASED"
fi

is_x86_64=no
is_i386=no
is_sparc=no
is_mips=no
is_arm=no
is_ppc=no
is_riscv=no
is_aarch64=no

case "${host_cpu}" in
	i[3456]86*)
		is_i386=yes
		;;
	x86_64* | amd64*)
		is_x86_64=yes
		;;
	arm*)
		is_arm=yes
		;;
	mips*)
		is_mips=yes
		;;
	sparc*)
		is_sparc=yes
		;;
	ppc* | powerpc*)
		is_ppc=yes
		;;
	riscv*)
		is_riscv=yes
		;;
	aarch64*)
		is_aarch64=yes
		;;
esac

AM_CONDITIONAL([I386], [test "$is_i386" = yes])
AM_CONDITIONAL([X86_64], [test "$is_x86_64" = yes])
AM_CONDITIONAL([ARM], [test "$is_arm" = yes])
AM_CONDITIONAL([SPARC], [test "$is_sparc" = yes])
AM_CONDITIONAL([MIPS], [test "is_mips" = yes])
AM_CONDITIONAL([PPC], [test "is_ppc" = yes])
AM_CONDITIONAL([RISCV], [test "is_riscv" = yes])
AM_CONDITIONAL([AARCH64], [test "is_aarch64" = yes])

dnl our main libraries
dnl we use single quotes so that $top_buildir is evaluated in the makefiles,
dnl not here.
AC_SUBST(LIBTT, '$(top_builddir)/lib/tt/lib/libtt.la')
AC_SUBST(LIBXIN, '$(top_builddir)/lib/DtXinerama/libDtXinerama.la')
AC_SUBST(LIBWIDGET, '$(top_builddir)/lib/DtWidget/libDtWidget.la')
AC_SUBST(LIBTERM, '$(top_builddir)/lib/DtTerm/libDtTerm.la')
AC_SUBST(LIBSVC, '$(top_builddir)/lib/DtSvc/libDtSvc.la')
AC_SUBST(LIBSEARCH, '$(top_builddir)/lib/DtSearch/libDtSearch.la')
AC_SUBST(LIBPRINT, '$(top_builddir)/lib/DtPrint/libDtPrint.la')
AC_SUBST(LIBMRM, '$(top_builddir)/lib/DtMrm/libDtMrm.la')
AC_SUBST(LIBMMDB, '$(top_builddir)/lib/DtMmdb/libDtMmdb.la')
AC_SUBST(LIBHELP, '$(top_builddir)/lib/DtHelp/libDtHelp.la')
AC_SUBST(LIBCSA, '$(top_builddir)/lib/csa/libcsa.la')

AC_SUBST(DTCLIENTLIBS, '$(LIBPRINT) $(LIBHELP) $(LIBWIDGET) $(LIBSVC) \
$(LIBTT) $(LIBXIN)')

dnl set up come convenience replacements for global include dirs
AC_SUBST(DT_INCDIR, '-I$(top_builddir)/include/Dt')
AC_SUBST(DTI_INCDIR, '-I$(top_builddir)/include/DtI')
AC_SUBST(TT_INCDIR, '-I$(top_builddir)/include/Tt')
AC_SUBST(XM_INCDIR, '-I$(top_builddir)/include/Xm')
AC_SUBST(CSA_INCDIR, '-I$(top_builddir)/include/csa')
AC_SUBST(SPC_INCDIR, '-I$(top_builddir)/include/SPC')

dnl language enables

AC_ARG_ENABLE([german],
        AS_HELP_STRING([--enable-german], [Build German locale (default=no)]),
        [enable_de="yes"], [enable_de=""]
)
AM_CONDITIONAL([GERMAN], [test -n "$enable_de"])

AC_ARG_ENABLE([italian],
        AS_HELP_STRING([--enable-italian], [Build Italian locale (default=no)]),
        [enable_it="yes"], [enable_it=""]
)
AM_CONDITIONAL([ITALIAN], [test -n "$enable_it"])

AC_ARG_ENABLE([french],
        AS_HELP_STRING([--enable-french], [Build French locale (default=no)]),
        [enable_fr="yes"], [enable_fr=""]
)
AM_CONDITIONAL([FRENCH], [test -n "$enable_fr"])

AC_ARG_ENABLE([spanish],
        AS_HELP_STRING([--enable-spanish], [Build Spanish locale (default=no)]),
        [enable_es="yes"], [enable_es=""]
)
AM_CONDITIONAL([SPANISH], [test -n "$enable_es"])

AC_ARG_ENABLE([japanese],
        AS_HELP_STRING([--enable-japanese], [Build Japanese locale (default=no)]),
        [enable_ja="yes"], [enable_ja=""]
)
AM_CONDITIONAL([JAPANESE], [test -n "$enable_ja"])

AC_ARG_ENABLE([chinese],
        AS_HELP_STRING([--enable-chinese], [Build Chinese (zh_CN.UTF-8) locale (default=no)]),
        [enable_zh="yes"], [enable_zh=""]
)
AM_CONDITIONAL([CHINESE], [test -n "$enable_zh"])

AC_ARG_ENABLE([chinese-tw],
        AS_HELP_STRING([--enable-chinese-tw], [Build Chinese Traditional (zh_TW.UTF-8) locale (default=no)]),
        [enable_zt="yes"], [enable_zt=""]
)
AM_CONDITIONAL([CHINESE_TW], [test -n "$enable_zt"])

dnl interface font
AC_ARG_ENABLE([misc-fixed],
        AS_HELP_STRING([--enable-misc-fixed], [Set interface font to misc-fixed (default=no)]),
        [enable_misc_fixed="yes"], [enable_misc_fixed=""]
)
AM_CONDITIONAL([MISC_FIXED], [test -n "$enable_misc_fixed"])

dnl Build the help and dtinfo docs?
AC_ARG_ENABLE([docs],
        AS_HELP_STRING([--disable-docs], [Disable building help/dtinfo docs (default=no)]),
        [test "x$enableval" = "xno" && disable_docs="yes"], [disable_docs=""]
)
AM_CONDITIONAL([BUILD_DOCS], [test -z "$disable_docs"])

dnl Xrender usage
AC_ARG_ENABLE([xrender],
        AS_HELP_STRING([--disable-xrender], [Disable use of the Xrender extension (default=auto)]),
        [disable_xrender="yes"], [disable_xrender=""]
)

dnl dtterm installation permissions
AC_ARG_ENABLE([dtterm-setuid],
        [AS_HELP_STRING([--enable-dtterm-setuid], [Require setuid-root dtterm (default: auto)])
AS_HELP_STRING([--disable-dtterm-setuid], [Install dtterm without setuid root])],
        [], [enable_dtterm_setuid=auto])
AS_CASE([$enable_dtterm_setuid], [yes|no|auto], [],
        [AC_MSG_ERROR([invalid value for --enable-dtterm-setuid: $enable_dtterm_setuid (use yes, no, or auto)])])

dnl dtappgather installation permissions
AC_ARG_ENABLE([dtappgather-setuid],
        [AS_HELP_STRING([--enable-dtappgather-setuid], [Require setuid-root dtappgather (default: auto)])
AS_HELP_STRING([--disable-dtappgather-setuid], [Leave dtappgather privileges to the installer])],
        [], [enable_dtappgather_setuid=auto])
AS_CASE([$enable_dtappgather_setuid], [yes|no|auto], [],
        [AC_MSG_ERROR([invalid value for --enable-dtappgather-setuid: $enable_dtappgather_setuid (use yes, no, or auto)])])
AM_CONDITIONAL([INSTALL_DTAPPGATHER_SETUID], [test "$enable_dtappgather_setuid" != no])
AM_CONDITIONAL([REQUIRE_DTAPPGATHER_SETUID], [test "$enable_dtappgather_setuid" = yes])

dnl copied from xdm...

AC_ARG_WITH(utmp_file,
  AS_HELP_STRING([--with-utmp-file=<pathname>],
    [specify file to pass to sessreg -u for current logins])
AS_HELP_STRING([--without-utmp-file],
    [specify passing "none" to sessreg -u to not record logins in utmp]),
  [UTMP_FILE="$withval"])
if test "x$UTMP_FILE" = "xyes" ; then
  UTMP_FILE=""
elif test "x$UTMP_FILE" = "xno" ; then
  UTMP_FILE="none"
fi
AC_MSG_CHECKING([for path to file listing current logins for sessreg])
if test "x$UTMP_FILE" = "x" ; then
  AC_MSG_RESULT([use sessreg default])
else
  AC_MSG_RESULT([$UTMP_FILE])
fi
AM_CONDITIONAL(SET_UTMP_FILE, test x$UTMP_FILE != x)
AC_SUBST(UTMP_FILE)

AC_ARG_WITH(wtmp_file,
  AS_HELP_STRING([--with-wtmp-file=<pathname>],
    [specify file to pass to sessreg -w for login history])
AS_HELP_STRING([--without-wtmp-file],
    [specify passing "none" to sessreg -w to not record logins in wtmp]),
  [WTMP_FILE="$withval"])
if test "x$WTMP_FILE" = "xyes" ; then
  WTMP_FILE=""
elif test "x$WTMP_FILE" = "xno" ; then
  WTMP_FILE="none"
fi
AC_MSG_CHECKING([for path to file listing login history for sessreg])
if test "x$WTMP_FILE" = "x" ; then
  AC_MSG_RESULT([use sessreg default])
else
  AC_MSG_RESULT([$WTMP_FILE])
fi
AM_CONDITIONAL(SET_WTMP_FILE, test x$WTMP_FILE != x)
AC_SUBST(WTMP_FILE)

dnl hmmm...
RM="rm -f"
AC_SUBST(RM)
CP="cp -f"
AC_SUBST(CP)

dnl ----------------------------------------------------------------------
dnl Packager-overridable roots.
dnl
dnl Each "top" is exposed both as an automake-substituted variable (for
dnl Makefile.am) and as a C preprocessor macro in cde_config.h (so source
dnl code can use it directly without each Makefile.am having to add a
dnl -DCDE_*_TOP=... define). Defaults preserve the historical CDE layout.
dnl ----------------------------------------------------------------------

AC_ARG_WITH([cde-data-dir],
    AS_HELP_STRING([--with-cde-data-dir=DIR],
        [directory for CDE arch-independent data
         (backdrops, palettes, types, app-defaults, appconfig,
         factory config, infolib, lib/nls) @<:@default=PREFIX@:>@]),
    [CDE_DATA_TOP="$withval"],
    [CDE_DATA_TOP='${prefix}'])

AC_ARG_WITH([cde-config-dir],
    AS_HELP_STRING([--with-cde-config-dir=DIR],
        [directory for CDE system configuration @<:@default=/etc/dt@:>@]),
    [CDE_CONFIGURATION_TOP="$withval"],
    [CDE_CONFIGURATION_TOP="/etc/dt"])

AC_ARG_WITH([cde-state-dir],
    AS_HELP_STRING([--with-cde-state-dir=DIR],
        [directory for CDE runtime state/logs @<:@default=/var/dt@:>@]),
    [CDE_LOGFILES_TOP="$withval"],
    [CDE_LOGFILES_TOP="/var/dt"])

AC_ARG_WITH([cde-libexec-dir],
    AS_HELP_STRING([--with-cde-libexec-dir=DIR],
        [directory for CDE-internal helper binaries
         (rpc.cmsd, ttsession, ...) @<:@default=BINDIR@:>@]),
    [CDE_LIBEXEC_DIR="$withval"],
    [CDE_LIBEXEC_DIR='${bindir}'])

dnl CDE_INSTALLATION_TOP follows --prefix. The previous code used
dnl ${ac_default_prefix} which always resolves to AC_PREFIX_DEFAULT
dnl (/usr/dt) regardless of --prefix, so packagers passing --prefix=/usr
dnl unexpectedly got /usr/dt baked into their binaries.
CDE_INSTALLATION_TOP='${prefix}'
CDE_DTKSH_DATA_DIR='${CDE_DATA_TOP}/dtksh'
CDE_USER_TOP=.dt

AC_SUBST(CDE_INSTALLATION_TOP)
AC_SUBST(CDE_DTKSH_DATA_DIR)
AC_SUBST(CDE_DATA_TOP)
AC_SUBST(CDE_CONFIGURATION_TOP)
AC_SUBST(CDE_LOGFILES_TOP)
AC_SUBST(CDE_LIBEXEC_DIR)
AC_SUBST(CDE_USER_TOP)

dnl Resolve the substitution vars now (expanding ${prefix}/${bindir})
dnl so the values land as concrete strings in cde_config.h. The
dnl "prefix=NONE" idiom is the autoconf-recommended way to do this
dnl from configure.ac without writing a custom m4 macro.
test "x$prefix"      = xNONE && prefix="$ac_default_prefix"
test "x$exec_prefix" = xNONE && exec_prefix="$prefix"
eval _cde_install_top="\"$CDE_INSTALLATION_TOP\""
eval _cde_data_top="\"$CDE_DATA_TOP\""
eval _cde_libexec_dir="\"$CDE_LIBEXEC_DIR\""
eval _cde_libexec_dir="\"$_cde_libexec_dir\""

dnl Fully expanded bindir for generated files that are not processed by
dnl make (systemd units, rc scripts, the xsessions .desktop entry).  Using
dnl @bindir@ there left a literal "${exec_prefix}/bin" that neither
dnl systemd nor display managers expand, so dtlogin.service and the
dnl CDE session entry could not start.
eval CDE_BINDIR="\"$bindir\""
eval CDE_BINDIR="\"$CDE_BINDIR\""
AC_SUBST(CDE_BINDIR)

dnl dtsession: libICE's _IceTransNoListen() lets the session manager stop
dnl listening on TCP.  Old libICE builds may not export it, so check.
AC_CHECK_LIB([ICE], [_IceTransNoListen],
    [AC_DEFINE([HAVE_ICETRANSNOLISTEN], [1],
        [Define if libICE exports _IceTransNoListen])])

AC_DEFINE_UNQUOTED([CDE_INSTALLATION_TOP], ["$_cde_install_top"],
    [Top of the CDE installation tree (== --prefix)])
AC_DEFINE_UNQUOTED([CDE_DATA_TOP], ["$_cde_data_top"],
    [Top of the CDE arch-independent data tree])
AC_DEFINE_UNQUOTED([CDE_CONFIGURATION_TOP], ["$CDE_CONFIGURATION_TOP"],
    [Top of the CDE system configuration tree])
AC_DEFINE_UNQUOTED([CDE_LOGFILES_TOP], ["$CDE_LOGFILES_TOP"],
    [Top of the CDE runtime state/log tree])
AC_DEFINE_UNQUOTED([CDE_LIBEXEC_DIR], ["$_cde_libexec_dir"],
    [Directory for CDE-internal helper binaries])

dnl This variable will contain a list of programs that were not found,
dnl but are required to build CDE.  At the end, if the variable is
dnl non-empty, an error message will be printed, listing the missing
dnl programs.  We don't bother with the simple expected commands like
dnl ln, cp, etc...

MISSING_PROGS=""

AC_PROG_CPP

dnl we need a real preprocessor, not gcc -E.  We will call it GENCPP.
dnl We will go with BSD's tradcpp here...  This is used for
dnl pre-processing during building of CDE - in the way imake used to
dnl do.  This is not a replacement for cpp, used at runtime by
dnl software such as tt_type_comp.
AC_SUBST(GENCPP, '$(top_builddir)/util/tradcpp/tradcpp')

LT_INIT

dnl make sure it's installed
AC_PROG_YACC
if test -z "$ac_cv_prog_YACC"; then
   MISSING_PROGS="[bison or byacc] ${MISSING_PROGS}"
fi

AC_PROG_LEX(noyywrap)
if test -z "$ac_cv_prog_LEX"; then
   MISSING_PROGS="[flex or lex] ${MISSING_PROGS}"
fi

AC_PROG_INSTALL
AC_PROG_LN_S
AC_PROG_MAKE_SET
AC_PROG_SED
AC_PROG_AWK
AC_PROG_GREP

dnl AC_PROG_AR
AC_PROG_RANLIB

AC_C_CONST
AC_C_BIGENDIAN
AC_C_INLINE
AC_C_CHAR_UNSIGNED
AC_C_FLEXIBLE_ARRAY_MEMBER
AC_SYS_POSIX_TERMIOS

AX_PTHREAD

AC_PATH_X
AC_PATH_XTRA

dnl check some compiler flags
C_FLAG_CHECK([-Wno-format-truncation])
CXX_FLAG_CHECK([-Wno-format-truncation])

C_FLAG_CHECK([-fno-strict-aliasing])
CXX_FLAG_CHECK([-fno-strict-aliasing])

C_FLAG_CHECK([-Wno-write-strings])
CXX_FLAG_CHECK([-Wno-write-strings])

C_FLAG_CHECK([-Wno-unused-result])
CXX_FLAG_CHECK([-Wno-unused-result])


dnl Add X11 goodies here
EXTRA_LIBS="${X_LIBS} ${EXTRA_LIBS}"
EXTRA_INCS="${X_CFLAGS} ${EXTRA_INCS}"

AC_FUNC_FORK

dnl programs with full paths

dnl - KSH, some systems call it as ksh93
AC_PATH_PROG(KSH, ksh)
if test -z "$ac_cv_path_KSH"; then
   AC_PATH_PROG(KSH, ksh93)
   if test -z "$ac_cv_path_KSH"; then
      AC_PATH_PROG(KSH, mksh)
      if test -z "$ac_cv_path_KSH"; then
        MISSING_PROGS="[ksh or ksh93] ${MISSING_PROGS}"
      fi
   fi
fi

dnl python3 for dtbrowsertheme's first line (optional)
AC_PATH_PROGS(PYTHON3, python3 python3.14 python3.13 python3.12 python3.11 python3.10 python3.9)

AC_PATH_PROG(XRDB, xrdb)
if test -z "$ac_cv_path_XRDB"; then
   MISSING_PROGS="xrdb ${MISSING_PROGS}"
fi

AC_PATH_PROG(PERL, perl)
if test -z "$ac_cv_path_PERL"; then
   MISSING_PROGS="perl ${MISSING_PROGS}"
fi


dnl we need to use cpp for some things, like tooltalk and other
dnl runtime uses.  So look for the system's cpp.  NOTE: this is NOT
dnl the CPP (gcc -E) set by AC_PROG_CPP.  At this point I don't know
dnl if we should even bother looking for that as we can't really use
dnl it.
AC_PATH_PROG(CPP_PROGRAM, cpp, ,
       [/lib:/usr/bin:/usr/ccs/lib/:/usr/lib:/usr/libexec:/opt/langtools/lbin:$PATH])
if test -z "$ac_cv_path_CPP_PROGRAM"; then
   MISSING_PROGS="cpp ${MISSING_PROGS}"
fi

dnl major external program dependencies
AC_CHECK_PROGS(BDFTOPCF, bdftopcf)
if test -z "$ac_cv_prog_BDFTOPCF"; then
   MISSING_PROGS="bdftopcf ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(MKFONTDIR, mkfontdir)
if test -z "$ac_cv_prog_MKFONTDIR"; then
   MISSING_PROGS="mkfontdir ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(GZIP, gzip)
if test -z "$ac_cv_prog_GZIP"; then
   MISSING_PROGS="gzip ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(M4, m4)
if test -z "$ac_cv_prog_M4"; then
   MISSING_PROGS="m4 ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(RPCGEN, rpcgen)
if test -z "$ac_cv_prog_RPCGEN"; then
   MISSING_PROGS="rpcgen ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(GENCAT, gencat)
if test -z "$ac_cv_prog_GENCAT"; then
   MISSING_PROGS="gencat ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(ONSGMLS, onsgmls)
if test -z "$ac_cv_prog_ONSGMLS"; then
   MISSING_PROGS="onsgmls ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(SESSREG, sessreg)
if test -z "$ac_cv_prog_SESSREG"; then
   MISSING_PROGS="sessreg ${MISSING_PROGS}"
fi
dnl ancient compress program (ncompress pkg, usually)
AC_CHECK_PROGS(COMPRESS, compress)
if test -z "$ac_cv_prog_COMPRESS"; then
   MISSING_PROGS="compress ${MISSING_PROGS}"
fi
AC_CHECK_PROGS(UNCOMPRESS, uncompress)
if test -z "$ac_cv_prog_UNCOMPRESS"; then
   MISSING_PROGS="uncompress ${MISSING_PROGS}"
fi

dnl Used to check if program 'tic' is available to install terminfo files
AC_CHECK_PROGS(TIC, tic, :)

dnl headers
AC_CHECK_HEADERS([locale.h poll.h sys/poll.h security/pam_appl.h utempter.h wordexp.h])

dnl Xrender header
AC_CHECK_HEADERS([X11/extensions/Xrender.h], [],
    [ disable_xrender="yes"], [#include <X11/Xlib.h>])

dnl libraries
AC_CHECK_LIB(m, cosf)
AC_SEARCH_LIBS(dlopen, [dl dld], [], [])

dnl dtaction includes crypt.h directly on Linux and Solaris.
dnl Other platforms may declare crypt() through different system headers.
AS_CASE([$host_os],
    [linux*|solaris*|sunos*], [
        AC_CHECK_HEADERS([crypt.h], [],
            [AC_MSG_ERROR([crypt.h is required on this platform; install the libcrypt development headers])])
    ])

dnl crypt() may be supplied by libc or by a separate libcrypt.
AC_SEARCH_LIBS([crypt], [crypt], [],
    [AC_MSG_ERROR([crypt() was not found in libc or libcrypt; install the libcrypt development library])])
dnl this should be configurable, for now it is required
AC_CHECK_LIB(Xinerama, XineramaQueryScreens,
                [SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DUSE_XINERAMA"],
                [AC_MSG_ERROR([libXinerama not found])], $X_LIBS)

dnl dtstyle/dttouchpad: touchpad settings use XInput 1.5 device
dnl properties (X.Org 1.6+).  Optional: without libXi they are left out.
have_xi_props=no
AC_CHECK_LIB([Xi], [XListDeviceProperties],
    [AC_CHECK_HEADER([X11/extensions/XInput.h], [have_xi_props=yes], [],
        [#include <X11/Xlib.h>])], [], $X_LIBS)
XILIB=
if test "$have_xi_props" = yes; then
    AC_DEFINE([HAVE_XI_PROPS], [1],
        [Define if libXi supports XInput device properties])
    XILIB=-lXi
fi
AC_SUBST(XILIB)
AM_CONDITIONAL([HAVE_XI_PROPS], [test "$have_xi_props" = yes])

dnl dttouch: touchscreen gestures need XInput 2.2 (touch grabs) and
dnl XTest.  Optional: without them dttouch is not built.
have_xi_touch=no
AC_CHECK_LIB([Xi], [XIGrabTouchBegin],
    [AC_CHECK_LIB([Xtst], [XTestFakeButtonEvent],
        [AC_CHECK_HEADERS([X11/extensions/XInput2.h X11/extensions/XTest.h],
            [have_xi_touch=yes], [have_xi_touch=no; break],
            [#include <X11/Xlib.h>])], [], $X_LIBS)], [], $X_LIBS)
AM_CONDITIONAL([HAVE_XI_TOUCH], [test "$have_xi_touch" = yes])

dnl dtsuperkey: the Windows key alone opens the application menu; it
dnl watches XInput 2 raw key events.  Optional.
have_xi2=no
AC_CHECK_LIB([Xi], [XISelectEvents],
    [AC_CHECK_HEADER([X11/extensions/XInput2.h], [have_xi2=yes], [],
        [#include <X11/Xlib.h>])], [], $X_LIBS)
AM_CONDITIONAL([HAVE_XI2], [test "$have_xi2" = yes])

dnl Motif's cursor and message bitmaps (X11/bitmaps/xm_*): openSUSE's
dnl Motif package leaves them out, so use CDE's copy when they are missing.
AC_CHECK_HEADER([X11/bitmaps/xm_error], [],
    [CPP_COMPILER_FLAGS="${CPP_COMPILER_FLAGS} "'-I$(top_srcdir)/include/motif-bitmaps'])

dnl Backdrop pictures: Motif 2.3's PNG reader gets the colours of RGB,
dnl palette and greyscale PNGs wrong, so CDE reads PNG itself when
dnl libpng is available (lib/DtWidget/Picture.c).  Optional.
dnl pkg-config first: some systems (openSUSE) have only libpng16.so and
dnl include/libpng16/png.h, which plain -lpng and <png.h> miss.
have_libpng=no
PNGLIB=
PKG_CHECK_MODULES([LIBPNG], [libpng], [have_libpng=yes],
    [PKG_CHECK_MODULES([LIBPNG], [libpng16], [have_libpng=yes], [:])])
if test "$have_libpng" = yes; then
    CPP_COMPILER_FLAGS="${CPP_COMPILER_FLAGS} ${LIBPNG_CFLAGS}"
    PNGLIB="${LIBPNG_LIBS}"
else
    AC_CHECK_LIB([png], [png_create_read_struct],
        [AC_CHECK_HEADER([png.h], [have_libpng=yes; PNGLIB=-lpng])])
fi
if test "$have_libpng" = yes; then
    AC_DEFINE([HAVE_LIBPNG], [1], [Define if libpng is available])
fi
AC_SUBST(PNGLIB)

dnl dtwm: follow monitor hotplug and resolution changes with RandR.
dnl Optional: without libXrandr dtwm keeps the screen layout it
dnl started with, as before.
have_xrandr=no
AC_CHECK_LIB([Xrandr], [XRRUpdateConfiguration],
    [AC_CHECK_HEADER([X11/extensions/Xrandr.h], [have_xrandr=yes], [],
        [#include <X11/Xlib.h>])], [], $X_LIBS)
XRANDRLIB=
if test "$have_xrandr" = yes; then
    AC_DEFINE([HAVE_XRANDR], [1], [Define if libXrandr is available])
    XRANDRLIB=-lXrandr
fi
AC_SUBST(XRANDRLIB)

dnl D-Bus: desktop services on the session bus (dtsession answers
dnl org.freedesktop.ScreenSaver, so video players can keep the screen
dnl from locking).  Optional; without it CDE uses ToolTalk only.
AC_ARG_WITH([dbus],
    [AS_HELP_STRING([--without-dbus],
        [do not offer desktop services on D-Bus @<:@default: if found@:>@])],
    [], [with_dbus=check])
have_dbus=no
if test "x$with_dbus" != xno; then
    PKG_CHECK_MODULES([DBUS], [dbus-1 >= 1.6], [have_dbus=yes],
        [if test "x$with_dbus" = xyes; then
             AC_MSG_ERROR([--with-dbus was given, but dbus-1 was not found])
         fi])
fi
if test "$have_dbus" = yes; then
    AC_DEFINE([HAVE_DBUS], [1], [Define if libdbus-1 is available])
fi
AM_CONDITIONAL([HAVE_DBUS], [test "$have_dbus" = yes])

dnl dtsession: XScreenSaverSuspend (libXss 1.1) keeps the screen saver
dnl and DPMS off while an application inhibits them.  Without it,
dnl dtsession resets the saver timer every 30 seconds instead.
AC_CHECK_LIB([Xss], [XScreenSaverSuspend],
    [AC_DEFINE([HAVE_XSCREENSAVERSUSPEND], [1],
        [Define if libXss has XScreenSaverSuspend])], [], $X_LIBS)

dnl Special check for tirpc...
AC_CHECK_LIB(tirpc, svc_register,
      [CFLAGS="${CFLAGS} -DOPT_TIRPC -I/usr/include/tirpc";
       CXXFLAGS="${CXXFLAGS} -DOPT_TIRPC -I/usr/include/tirpc";
       TIRPCLIB=-ltirpc])
AC_SUBST(TIRPCLIB)

dnl clnt_create_timed (Solaris, BSD, libtirpc): libcsa and rpc.cmsd use
dnl it so that an unreachable host costs seconds, not a minute.
save_LIBS="$LIBS"
LIBS="$TIRPCLIB $LIBS"
AC_CHECK_FUNCS([clnt_create_timed])
LIBS="$save_LIBS"

dnl libtirpc before 1.3.2 sizes per-descriptor tables from the hard
dnl RLIMIT_NOFILE (__rpc_dtbsize); with systemd's 1048576 every RPC
dnl client fails ("clnt_dg_create: out of memory") on 32-bit systems.
dnl libtt then lowers the hard limit at load (tt_global_env.C).
if test -n "$TIRPCLIB" && test -n "$PKG_CONFIG" &&
   $PKG_CONFIG --exists libtirpc &&
   ! $PKG_CONFIG --atleast-version=1.3.2 libtirpc; then
    AC_MSG_NOTICE([libtirpc < 1.3.2: limiting RLIMIT_NOFILE for RPC])
    CFLAGS="${CFLAGS} -DTIRPC_HARD_NOFILE_BUG"
    CXXFLAGS="${CXXFLAGS} -DTIRPC_HARD_NOFILE_BUG"
fi

dnl see if the rpc_inline_t type exists
AC_CHECK_TYPE(rpc_inline_t, [],
   [AC_DEFINE_UNQUOTED([rpc_inline_t], [int32_t],
       [Define to int32_t if not defined by including rpc/rpc.h])],
[
AC_INCLUDES_DEFAULT
#include <rpc/rpc.h>
])

dnl check sizeof time_t for RPC
AC_CHECK_SIZEOF([int])
AC_CHECK_SIZEOF([long])
AC_CHECK_SIZEOF([long long])
AC_CHECK_SIZEOF([time_t])

AC_STRUCT_TIMEZONE
AC_CHECK_DECLS([timezone],,,
        [#include <time.h>])
AC_CHECK_MEMBERS([struct tm.tm_gmtoff],,,
        [#include <time.h>])

dnl jpeg
AC_CHECK_LIB(jpeg, jpeg_read_header, [JPEGLIB="-ljpeg"],
             [AC_MSG_ERROR([libjpeg not found, please install it])],
             [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_SUBST(JPEGLIB)

dnl lmdb
AC_CHECK_LIB(lmdb, mdb_version, [LMDBLIB="-llmdb"],
             [AC_MSG_ERROR([liblmdb not found, please install it])],
             [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_SUBST(LMDBLIB)

dnl Setup XTOOLLIB - we do it in this specific order to avoid ordering
dnl issues
XTOOLLIB=""
AC_CHECK_LIB(X11, XOpenDisplay, [XTOOLLIB="-lX11"], ,
                  [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(Xext, XextFindDisplay, [XTOOLLIB="-lXext ${XTOOLLIB}"], ,
                  [${EXTRA_INCS} ${EXTRA_LIBS}])
if test "x$disable_xrender" != "xyes" ; then
   AC_CHECK_LIB(Xrender, XRenderComposite,
                         [XTOOLLIB="-lXrender ${XTOOLLIB}";
                          SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DUSE_XRENDER"], ,
                         [${EXTRA_INCS} ${EXTRA_LIBS}])
fi
AC_CHECK_LIB(Xau, XauReadAuth, [XTOOLLIB="-lXau ${XTOOLLIB}"], ,
                  [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(Xpm, XpmLibraryVersion, [XTOOLLIB="-lXpm ${XTOOLLIB}"], ,
                  [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(Xt, XtInitialize, [XTOOLLIB="-lXt ${XTOOLLIB}"], ,
                 [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(Xmu, XmuMakeAtom, [XTOOLLIB="-lXmu ${XTOOLLIB}"], ,
                 [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(ICE, IceCloseConnection, [XTOOLLIB="-lICE ${XTOOLLIB}"], ,
                  [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(SM, SmcOpenConnection, [XTOOLLIB="-lSM ${XTOOLLIB}"], ,
                 [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_CHECK_LIB(Xm, XmTextSetString, [XTOOLLIB="-lXm ${XTOOLLIB}"], ,
                 [${EXTRA_INCS} ${EXTRA_LIBS}])
XTOOLLIB="${EXTRA_INCS} ${EXTRA_LIBS} ${X_EXTRA_LIBS} ${XTOOLLIB}"
AC_SUBST([XTOOLLIB])

dnl only needed by dtlogin
AC_CHECK_LIB(Xdmcp, XdmcpFlush, [XDMCPLIB="-lXdmcp"], [XDMCPLIB=""],
                 [${EXTRA_INCS} ${EXTRA_LIBS}])
AC_SUBST(XDMCPLIB)

dnl iconv
AM_ICONV

dnl Session entries for display managers (SDDM, GDM, LightDM, greetd,
dnl ly...), so "CDE" is offered at their login screens after make install.
dnl --with-xsessions-dir=no / --with-wayland-sessions-dir=no skip them
dnl (packages that install them themselves).
case "x$prefix" in
  x/usr|x/usr/local|x/usr/dt|xNONE) _cde_sessions_base=/usr/share ;;
  *) _cde_sessions_base="${prefix}/share" ;;
esac
AC_ARG_WITH([xsessions-dir],
  AS_HELP_STRING([--with-xsessions-dir=DIR],
    [where to install the CDE X session entry (default: /usr/share/xsessions, or PREFIX/share/xsessions; "no" to skip)]),
  [XSESSIONS_DIR="$withval"],
  [XSESSIONS_DIR="${_cde_sessions_base}/xsessions"])
AC_ARG_WITH([wayland-sessions-dir],
  AS_HELP_STRING([--with-wayland-sessions-dir=DIR],
    [where to install the CDE (Xwayland) session entry (default: /usr/share/wayland-sessions, or PREFIX/share/wayland-sessions; "no" to skip)]),
  [WAYLAND_SESSIONS_DIR="$withval"],
  [WAYLAND_SESSIONS_DIR="${_cde_sessions_base}/wayland-sessions"])
dnl Other desktops' XDG autostart: after a CDE session, put back the
dnl Firefox, Chrome and session settings the CDE theme changed (in case
dnl the CDE session did not end normally).  "no" skips it.
case "x$prefix" in
  x/usr|x/usr/local|x/usr/dt|xNONE) _cde_autostart_dir=/etc/xdg/autostart ;;
  *) _cde_autostart_dir="${prefix}/etc/xdg/autostart" ;;
esac
AC_ARG_WITH([xdg-autostart-dir],
  AS_HELP_STRING([--with-xdg-autostart-dir=DIR],
    [where to install the entry that restores other desktops' look after a CDE session (default: /etc/xdg/autostart, or PREFIX/etc/xdg/autostart; "no" to skip)]),
  [XDG_AUTOSTART_DIR="$withval"],
  [XDG_AUTOSTART_DIR="$_cde_autostart_dir"])
AC_SUBST(XSESSIONS_DIR)
AC_SUBST(WAYLAND_SESSIONS_DIR)
AC_SUBST(XDG_AUTOSTART_DIR)
AM_CONDITIONAL([INSTALL_XDG_AUTOSTART], [test "x$XDG_AUTOSTART_DIR" != xno])
AM_CONDITIONAL([INSTALL_XSESSION], [test "x$XSESSIONS_DIR" != xno])
AM_CONDITIONAL([INSTALL_WAYLAND_SESSION], [test "x$WAYLAND_SESSIONS_DIR" != xno])

dnl Service definitions for dtlogin, rpc.cmsd and rpc.ttdbserver
dnl (contrib/rc), for the init system(s) chosen here.  "make install"
dnl only copies them, with a README on how to enable them; it never
dnl enables a service.  auto: the build host's init system.
AC_ARG_WITH([init],
  AS_HELP_STRING([--with-init=LIST],
    [service files to install for dtlogin, rpc.cmsd and rpc.ttdbserver: auto, none, or a comma-separated list of systemd, sysv, openrc, runit, s6, dinit, bsd (this BSD's rc.d: freebsd, netbsd or openbsd), smf (default: auto)]),
  [CDE_INIT_LIST="$withval"],
  [CDE_INIT_LIST=auto])
AC_ARG_WITH([init-dir],
  AS_HELP_STRING([--with-init-dir=DIR],
    [where to install them, for one init system (default: DATADIR_TOP/config/INIT, e.g. /usr/dt/config/openrc; packages may give /etc/init.d, /etc/sv ...)]),
  [CDE_INIT_DIR="$withval"],
  [CDE_INIT_DIR=])
AC_MSG_CHECKING([for the init system(s) to install service files for])
_cde_bsd_rc=
AS_CASE([$host_os],
  [freebsd*|dragonfly*], [_cde_bsd_rc=freebsd],
  [netbsd*], [_cde_bsd_rc=netbsd],
  [openbsd*], [_cde_bsd_rc=openbsd])
_cde_have() { command -v "$1" >/dev/null 2>&1; }
if test "x$CDE_INIT_LIST" = xauto || test "x$CDE_INIT_LIST" = xyes; then
  dnl what runs now first; then what is installed (package builds
  dnl run in containers where no init system runs)
  if test -n "$_cde_bsd_rc"; then CDE_INIT_LIST=$_cde_bsd_rc
  else
    AS_CASE([$host_os],
      [solaris*], [CDE_INIT_LIST=smf],
      [linux*], [
        if test -d /run/systemd/system; then CDE_INIT_LIST=systemd
        elif test -x /sbin/openrc-run || _cde_have openrc-run; then CDE_INIT_LIST=openrc
        elif test -d /etc/dinit.d && _cde_have dinitctl; then CDE_INIT_LIST=dinit
        elif _cde_have s6-rc && test -d /etc/s6; then CDE_INIT_LIST=s6
        elif _cde_have runsvdir; then CDE_INIT_LIST=runit
        elif _cde_have systemctl || test -d /usr/lib/systemd/system ||
             test -d /lib/systemd/system; then CDE_INIT_LIST=systemd
        elif test -d /etc/init.d || test -d /etc/rc.d/init.d; then CDE_INIT_LIST=sysv
        else CDE_INIT_LIST=none
        fi],
      [CDE_INIT_LIST=none])
  fi
fi
CDE_INIT=
for _cde_i in `echo "$CDE_INIT_LIST" | tr ',' ' '`; do
  AS_CASE([$_cde_i],
    [no|none], [],
    [bsd], [test -n "$_cde_bsd_rc" ||
              AC_MSG_ERROR([--with-init=bsd: not a BSD host; name freebsd, netbsd or openbsd])
            CDE_INIT="$CDE_INIT $_cde_bsd_rc"],
    [systemd|sysv|openrc|runit|s6|dinit|freebsd|netbsd|openbsd|smf],
      [CDE_INIT="$CDE_INIT $_cde_i"],
    [AC_MSG_ERROR([--with-init: unknown init system "$_cde_i" (auto, none, systemd, sysv, openrc, runit, s6, dinit, bsd, freebsd, netbsd, openbsd, smf)])])
done
CDE_INIT=`echo $CDE_INIT`
AC_MSG_RESULT([${CDE_INIT:-none}])
if test -n "$CDE_INIT_DIR"; then
  AS_CASE([$CDE_INIT],
    [*" "*], [AC_MSG_ERROR([--with-init-dir needs exactly one init system in --with-init])],
    [""], [AC_MSG_ERROR([--with-init-dir given, but no init system (--with-init)])])
  AS_CASE([$CDE_INIT_DIR],
    [/*], [],
    [AC_MSG_ERROR([--with-init-dir must be an absolute path])])
fi
dnl "init=dir" pairs for "make install"
CDE_INIT_DIRS=
for _cde_i in $CDE_INIT; do
  if test -n "$CDE_INIT_DIR"; then _cde_d=$CDE_INIT_DIR
  else
    AS_CASE([$_cde_i],
      [sysv], [_cde_d=init.d],
      [dinit], [_cde_d=dinit.d],
      [freebsd|netbsd|openbsd], [_cde_d=rc.d],
      [_cde_d=$_cde_i])
    _cde_d="$_cde_data_top/config/$_cde_d"
  fi
  AS_CASE([$_cde_d],
    [*[[\ \|\&]]*], [AC_MSG_ERROR([init directory "$_cde_d": no spaces, | or & please])])
  CDE_INIT_DIRS="$CDE_INIT_DIRS $_cde_i=$_cde_d"
done
AC_SUBST(CDE_INIT)
AC_SUBST(CDE_INIT_DIRS)

dnl figure out pam support
dnl PAM is supported on Linux, FreeBSD and NetBSD.

dnl These are install destinations. libpam selects the runtime policy path.
AC_ARG_WITH([pam-dir],
  AS_HELP_STRING([--with-pam-dir=DIR],
    [absolute installation directory for dtlogin and dtsession PAM policies
     (default: /etc/pam.d; FreeBSD: /usr/local/etc/pam.d)]),
  [AS_CASE([$withval],
     [*/../*|*/..], [AC_MSG_ERROR([--with-pam-dir cannot contain '..' path components])],
     [/*], [PAM_CONFDIR="$withval"
            DTSESSION_PAM_CONFDIR="$withval"],
     [AC_MSG_ERROR([--with-pam-dir requires an absolute directory])])],
  [AS_IF([test "$build_freebsd" = yes],
     [PAM_CONFDIR=/usr/local/etc/pam.d],
     [PAM_CONFDIR=/etc/pam.d])
   DTSESSION_PAM_CONFDIR="$PAM_CONFDIR"])
AC_SUBST(PAM_CONFDIR)
AC_SUBST(DTSESSION_PAM_CONFDIR)

if test "$supports_pam" = "yes"
then
        AC_CHECK_LIB(pam, pam_start,
             [SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DHAS_PAM_LIBRARY";
	      PAMLIB="-lpam";
              AC_MSG_NOTICE([PAM configuration directory: $PAM_CONFDIR])])
        AC_SUBST(PAMLIB)
else
        AC_CHECK_LIB(pam, NOTSUPPORTED)
fi

AM_CONDITIONAL([HAS_PAM_LIBRARY], [test "x$ac_cv_lib_pam_pam_start" = "xyes"])

AC_ARG_ENABLE([dtsession-setuid],
        [AS_HELP_STRING([--enable-dtsession-setuid@<:@=auto|yes|no@:>@],
            [Require setuid-root dtsession with yes (default: auto, try only without PAM)])
AS_HELP_STRING([--disable-dtsession-setuid], [Leave dtsession privileges to the installer])],
        [], [enable_dtsession_setuid=auto])
AS_CASE([$enable_dtsession_setuid], [yes|no|auto], [],
        [AC_MSG_ERROR([invalid value for --enable-dtsession-setuid: $enable_dtsession_setuid (use yes, no, or auto)])])
AM_COND_IF([HAS_PAM_LIBRARY], [
    AS_IF([test "$enable_dtsession_setuid" = yes],
        [AC_MSG_ERROR([setuid-root dtsession cannot be requested with PAM enabled])])
    enable_dtsession_setuid=no
])
AM_CONDITIONAL([INSTALL_DTSESSION_SETUID], [test "$enable_dtsession_setuid" != no])
AM_CONDITIONAL([REQUIRE_DTSESSION_SETUID], [test "$enable_dtsession_setuid" = yes])

dnl figure out utempter support

AC_CHECK_LIB(utempter, utempter_add_record,
             [SOURCE_CPP_DEFINES="${SOURCE_CPP_DEFINES} -DHAS_UTEMPTER_LIBRARY"])

AM_CONDITIONAL([HAS_UTEMPTER_LIBRARY], [test "x$ac_cv_lib_utempter_utempter_add_record" = "xyes"])

AM_CONDITIONAL([INSTALL_DTTERM_SETUID],
    [test "$enable_dtterm_setuid" = yes ||
     { test "$enable_dtterm_setuid" = auto &&
       test "$ac_cv_lib_utempter_utempter_add_record" != yes; }])
AM_CONDITIONAL([REQUIRE_DTTERM_SETUID], [test "$enable_dtterm_setuid" = yes])

dnl Figure out TCL

SC_PATH_TCLCONFIG
SC_LOAD_TCLCONFIG

dnl check MISSING_PROGS - error out here if there's stuff in it.

if test -n "$MISSING_PROGS"; then
   AC_MSG_ERROR([Please install the following REQUIRED programs: ${MISSING_PROGS}])
fi

dnl Memory-safety hardening.  Every flag is used only if this compiler
dnl and linker accept it, so old toolchains build as before.
dnl --disable-hardening turns it all off.  Position-independent
dnl executables are not forced globally (that breaks libtool's shared
dnl libraries); only the setuid and network programs get PIE_CFLAGS and
dnl PIE_LDFLAGS, and only when the compiler does not already default to
dnl PIE and the test program really runs.
AC_ARG_ENABLE([hardening],
    AS_HELP_STRING([--disable-hardening],
        [do not build with stack protection, _FORTIFY_SOURCE and RELRO]),
    [], [enable_hardening=yes])
if test "x$enable_hardening" = xyes; then
    C_FLAG_CHECK([-fstack-protector-strong])
    if test "$cc_flag_check" != yes; then
        C_FLAG_CHECK([-fstack-protector])
    fi
    CXX_FLAG_CHECK([-fstack-protector-strong])
    C_FLAG_CHECK([-fstack-clash-protection])
    CXX_FLAG_CHECK([-fstack-clash-protection])
    C_FLAG_CHECK([-fcf-protection])
    CXX_FLAG_CHECK([-fcf-protection])

    dnl _FORTIFY_SOURCE needs optimization; skip it if the build (e.g.
    dnl dpkg-buildflags) already defines it.
    AC_MSG_CHECKING([whether to define _FORTIFY_SOURCE])
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
#if !defined(__OPTIMIZE__) || defined(_FORTIFY_SOURCE) || !defined(__GNUC__)
#error no
#endif
]])], [CPP_COMPILER_FLAGS="${CPP_COMPILER_FLAGS} -D_FORTIFY_SOURCE=2"
        AC_MSG_RESULT([yes])], [AC_MSG_RESULT([no])])

    AC_MSG_CHECKING([whether setuid and network programs need -pie])
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
#if !defined(__PIE__) && !defined(__pie__)
#error not PIE by default
#endif
]])], [AC_MSG_RESULT([no, already the default])],
    [if test "x$enable_shared" = xno; then
        dnl static convenience archives are not PIC: leave PIE off
        AC_MSG_RESULT([no, shared libraries are disabled])
     else
        cde_saved_cflags="$CFLAGS"; cde_saved_ldflags="$LDFLAGS"
        CFLAGS="$CFLAGS -fPIE"; LDFLAGS="$LDFLAGS -pie"
        AC_RUN_IFELSE([AC_LANG_PROGRAM([[static int x = 1;]], [[return x - 1;]])],
            [PIE_CFLAGS=-fPIE; PIE_LDFLAGS=-pie; AC_MSG_RESULT([yes])],
            [AC_MSG_RESULT([no, -pie does not work here])],
            [AC_LINK_IFELSE([AC_LANG_PROGRAM([[static int x = 1;]], [[return x - 1;]])],
                [PIE_CFLAGS=-fPIE; PIE_LDFLAGS=-pie; AC_MSG_RESULT([yes (cross)])],
                [AC_MSG_RESULT([no])])])
        CFLAGS="$cde_saved_cflags"; LDFLAGS="$cde_saved_ldflags"
     fi])

    for cde_ldflag in "-Wl,-z,relro" "-Wl,-z,now"; do
        AC_MSG_CHECKING([if the linker accepts $cde_ldflag])
        cde_saved_ldflags="$LDFLAGS"
        LDFLAGS="$LDFLAGS $cde_ldflag"
        AC_LINK_IFELSE([AC_LANG_PROGRAM([])],
            [AC_MSG_RESULT([yes])],
            [AC_MSG_RESULT([no]); LDFLAGS="$cde_saved_ldflags"])
    done
fi

AC_SUBST([PIE_CFLAGS])
AC_SUBST([PIE_LDFLAGS])

dnl Optional memory allocator for every CDE program, e.g.
dnl --with-malloc=mimalloc, hardened_malloc or jemalloc.  The library
dnl replaces malloc() when linked in.  Default: the system allocator.
AC_ARG_WITH([malloc],
    AS_HELP_STRING([--with-malloc=LIB],
        [link every program with allocator libLIB (mimalloc, hardened_malloc, jemalloc...)]),
    [], [with_malloc=no])
if test "x$with_malloc" != xno && test "x$with_malloc" != x; then
    AC_CHECK_LIB([$with_malloc], [malloc],
        [EXTRA_LIBS="-l$with_malloc ${EXTRA_LIBS}"],
        [AC_MSG_ERROR([--with-malloc: lib$with_malloc not found])])
fi

dnl set CPPFLAGS, CFLAGS, and CXXFLAGS.
dnl The Autoconf manual says that these are user variables and
dnl shouldn't be modified.  It suggests that you create a special
dnl variable and presumably add those to your Makefile.am files.  We
dnl have 192 of these currently, so... The user will just have to
dnl deal, or modify them here directly.
CPPFLAGS="${CPPFLAGS} ${SOURCE_CPP_DEFINES} ${CPP_COMPILER_FLAGS}"
CFLAGS="${CFLAGS} ${C_COMPILER_FLAGS} ${EXTRA_INCS} ${PTHREAD_CFLAGS}"
CXXFLAGS="${CXXFLAGS} ${CXX_COMPILER_FLAGS} ${EXTRA_INCS} ${PTHREAD_CFLAGS}"
LIBS="${EXTRA_LIBS} ${LIBS} ${PTHREAD_LIBS}"

dnl All of the makefiles we need to generate go here...
AC_CONFIG_FILES([
Makefile

util/Makefile
util/tradcpp/Makefile

lib/Makefile

lib/DtXinerama/Makefile

lib/tt/Makefile
lib/tt/mini_isam/Makefile
lib/tt/slib/Makefile
lib/tt/lib/Makefile
lib/tt/lib/api/Makefile
lib/tt/lib/api/dnd/Makefile
lib/tt/lib/api/c/Makefile
lib/tt/lib/tttk/Makefile
lib/tt/lib/db/Makefile
lib/tt/lib/mp/Makefile
lib/tt/lib/util/Makefile
lib/tt/bin/Makefile
lib/tt/bin/shell/Makefile
lib/tt/bin/ttauth/Makefile
lib/tt/bin/scripts/Makefile
lib/tt/bin/scripts/ttce2xdr
lib/tt/bin/tttar/Makefile
lib/tt/bin/tt_type_comp/Makefile
lib/tt/bin/tttrace/Makefile
lib/tt/bin/dbck/Makefile
lib/tt/bin/ttdbserverd/Makefile
lib/tt/bin/ttsession/Makefile

lib/DtSvc/Makefile

lib/DtSearch/Makefile
lib/DtSearch/raima/Makefile

lib/DtWidget/Makefile

lib/DtHelp/Makefile
lib/DtHelp/il/Makefile

lib/DtPrint/Makefile

lib/DtTerm/Term/Makefile
lib/DtTerm/Makefile
lib/DtTerm/TermView/Makefile
lib/DtTerm/util/Makefile
lib/DtTerm/TermPrim/Makefile

lib/DtMrm/Makefile

lib/csa/Makefile

lib/DtMmdb/Makefile
lib/DtMmdb/HardCopy/Makefile
lib/DtMmdb/StyleSheet/Makefile
lib/DtMmdb/api/Makefile
lib/DtMmdb/btree/Makefile
lib/DtMmdb/compression/Makefile
lib/DtMmdb/diskhash/Makefile
lib/DtMmdb/dstr/Makefile
lib/DtMmdb/dti_cc/Makefile
lib/DtMmdb/dti_excs/Makefile
lib/DtMmdb/dynhash/Makefile
lib/DtMmdb/hmphf/Makefile
lib/DtMmdb/index/Makefile
lib/DtMmdb/mgrs/Makefile
lib/DtMmdb/misc/Makefile
lib/DtMmdb/object/Makefile
lib/DtMmdb/oliasdb/Makefile
lib/DtMmdb/schema/Makefile
lib/DtMmdb/storage/Makefile
lib/DtMmdb/utility/Makefile

programs/Makefile

programs/backdrops/Makefile

programs/palettes/Makefile

programs/icons/Makefile

programs/dsdm/Makefile

programs/dthelp/Makefile
programs/dthelp/dthelpview/Makefile
programs/dthelp/dthelpgen/Makefile
programs/dthelp/dthelpprint/Makefile
programs/dthelp/parser/Makefile
programs/dthelp/parser/pass1/Makefile
programs/dthelp/parser/pass1/util/Makefile
programs/dthelp/parser/pass1/build/Makefile
programs/dthelp/parser/pass1/eltdef/Makefile
programs/dthelp/parser/pass1/helptag/Makefile
programs/dthelp/parser/pass1/parser/Makefile
programs/dthelp/parser/canon1/Makefile
programs/dthelp/parser/canon1/util/Makefile
programs/dthelp/parser/canon1/build/Makefile
programs/dthelp/parser/canon1/eltdef/Makefile
programs/dthelp/parser/canon1/helptag/Makefile
programs/dthelp/parser/canon1/parser/Makefile
programs/dthelp/parser/pass2/Makefile
programs/dthelp/parser/pass2/util/Makefile
programs/dthelp/parser/pass2/build/Makefile
programs/dthelp/parser/pass2/eltdef/Makefile
programs/dthelp/parser/pass2/htag2/Makefile
programs/dthelp/parser/pass2/parser/Makefile
programs/dthelp/parser/helptag/Makefile

programs/dtmail/Makefile
programs/dtmail/dtmail/Makefile
programs/dtmail/MotifApp/Makefile
programs/dtmail/dtmailpr/Makefile
programs/dtmail/libDtMail/Makefile
programs/dtmail/libDtMail/RFC/Makefile
programs/dtmail/libDtMail/Common/Makefile

programs/dtpad/Makefile

programs/dtfile/Makefile
programs/dtfile/dtcopy/Makefile

programs/dtwm/Makefile

programs/dtlogin/Makefile
programs/dtlogin/config/Makefile

programs/dtsession/Makefile
programs/dtsession/config/Makefile

programs/dthello/Makefile

programs/dtstyle/Makefile

programs/dtexec/Makefile

programs/dtdbcache/Makefile

programs/dticon/Makefile

programs/dtterm/Makefile

programs/dtcalc/Makefile

programs/dtaction/Makefile

programs/dtspcd/Makefile

programs/dtscreen/Makefile

programs/dtksh/Makefile
programs/dtksh/examples/Makefile

programs/dtcm/Makefile
programs/dtcm/libDtCmP/Makefile
programs/dtcm/server/Makefile
programs/dtcm/dtcm/Makefile

programs/dtsearchpath/Makefile
programs/dtsearchpath/libCliSrv/Makefile
programs/dtsearchpath/dtsp/Makefile
programs/dtsearchpath/dtappg/Makefile

programs/dtappbuilder/Makefile
programs/dtappbuilder/src/Makefile
programs/dtappbuilder/src/libAButil/Makefile
programs/dtappbuilder/src/libABobj/Makefile
programs/dtappbuilder/src/libABobjXm/Makefile
programs/dtappbuilder/src/libABil/Makefile
programs/dtappbuilder/src/abmf/Makefile
programs/dtappbuilder/src/ab/Makefile

programs/dtappintegrate/Makefile

programs/dtprintegrate/Makefile

programs/dtconfig/Makefile
programs/dtconfig/sun/Makefile

programs/dtcreate/Makefile

programs/dtprintinfo/Makefile

programs/fontaliases/Makefile

programs/dtdspmsg/Makefile

programs/ttsnoop/Makefile

programs/dtimsstart/Makefile

programs/dtpdm/Makefile

programs/dtsr/Makefile

programs/dtpdmd/Makefile

programs/dtinfo/Makefile
programs/dtinfo/tools/Makefile
programs/dtinfo/tools/misc/Makefile
programs/dtinfo/clients/Makefile
programs/dtinfo/clients/dtinfo_start/Makefile

programs/dtinfo/dtinfo/Makefile
programs/dtinfo/dtinfo/wwl/Makefile
programs/dtinfo/dtinfo/wwl/src/Makefile
programs/dtinfo/dtinfo/src/Makefile
programs/dtinfo/dtinfo/src/Widgets/Makefile
programs/dtinfo/dtinfo/src/Support/Makefile
programs/dtinfo/dtinfo/src/UAS/Makefile
programs/dtinfo/dtinfo/src/UAS/Base/Makefile
programs/dtinfo/dtinfo/src/UAS/MMDB/Makefile
programs/dtinfo/dtinfo/src/UAS/DtSR/Makefile
programs/dtinfo/dtinfo/src/Basic/Makefile
programs/dtinfo/dtinfo/src/OliasSearch/Makefile
programs/dtinfo/dtinfo/src/Marks/Makefile
programs/dtinfo/dtinfo/src/Graphics/Makefile
programs/dtinfo/dtinfo/src/Preferences/Makefile
programs/dtinfo/dtinfo/src/Managers/Makefile
programs/dtinfo/dtinfo/src/Other/Makefile
programs/dtinfo/dtinfo/src/Query/Makefile
programs/dtinfo/dtinfo/src/Agents/Makefile
programs/dtinfo/dtinfo/src/OnlineRender/Makefile
programs/dtinfo/dtinfo/src/Messages/Makefile
programs/dtinfo/dtinfo/src/cgm/Makefile
programs/dtinfo/dtinfo/install/Makefile
programs/dtinfo/dtinfo/install/lib/Makefile
programs/dtinfo/dtinfo/install/lib/bitmaps/Makefile

programs/types/Makefile

programs/tttypes/Makefile

programs/util/Makefile
programs/util/dttypes/Makefile

programs/dtopen/Makefile

programs/dtdocbook/Makefile
programs/dtdocbook/dtdocbook2man
programs/dtdocbook/dtdocbook2sdl
programs/dtdocbook/doc_utils/Makefile
programs/dtdocbook/dtsr/Makefile
programs/dtdocbook/infolib/Makefile
programs/dtdocbook/instant/Makefile
programs/dtdocbook/locales/Makefile
programs/dtdocbook/locales/de_DE.UTF-8/Makefile
programs/dtdocbook/locales/el_GR.UTF-8/Makefile
programs/dtdocbook/locales/en_US.UTF-8/Makefile
programs/dtdocbook/locales/es_ES.UTF-8/Makefile
programs/dtdocbook/locales/fr_FR.UTF-8/Makefile
programs/dtdocbook/locales/it_IT.UTF-8/Makefile
programs/dtdocbook/locales/ja_JP.UTF-8/Makefile
programs/dtdocbook/sgml/Makefile
programs/dtdocbook/spec/Makefile
programs/dtdocbook/tcl/Makefile
programs/dtdocbook/tpt/Makefile

programs/localized/Makefile
programs/localized/util/Makefile
programs/localized/C/Makefile
programs/localized/C/app-defaults/Makefile
programs/localized/C/config/Makefile
programs/localized/C/backdrops/Makefile
programs/localized/C/types/Makefile
programs/localized/C/palettes/Makefile
programs/localized/C/msg/Makefile
programs/localized/C/appmanager/Makefile
programs/localized/de_DE.UTF-8/Makefile
programs/localized/de_DE.UTF-8/app-defaults/Makefile
programs/localized/de_DE.UTF-8/config/Makefile
programs/localized/de_DE.UTF-8/backdrops/Makefile
programs/localized/de_DE.UTF-8/types/Makefile
programs/localized/de_DE.UTF-8/palettes/Makefile
programs/localized/de_DE.UTF-8/msg/Makefile
programs/localized/de_DE.UTF-8/appmanager/Makefile
programs/localized/fr_FR.UTF-8/Makefile
programs/localized/fr_FR.UTF-8/app-defaults/Makefile
programs/localized/fr_FR.UTF-8/config/Makefile
programs/localized/fr_FR.UTF-8/backdrops/Makefile
programs/localized/fr_FR.UTF-8/types/Makefile
programs/localized/fr_FR.UTF-8/palettes/Makefile
programs/localized/fr_FR.UTF-8/msg/Makefile
programs/localized/fr_FR.UTF-8/appmanager/Makefile
programs/localized/it_IT.UTF-8/Makefile
programs/localized/it_IT.UTF-8/app-defaults/Makefile
programs/localized/it_IT.UTF-8/config/Makefile
programs/localized/it_IT.UTF-8/backdrops/Makefile
programs/localized/it_IT.UTF-8/types/Makefile
programs/localized/it_IT.UTF-8/palettes/Makefile
programs/localized/it_IT.UTF-8/msg/Makefile
programs/localized/it_IT.UTF-8/appmanager/Makefile
programs/localized/es_ES.UTF-8/Makefile
programs/localized/es_ES.UTF-8/app-defaults/Makefile
programs/localized/es_ES.UTF-8/config/Makefile
programs/localized/es_ES.UTF-8/backdrops/Makefile
programs/localized/es_ES.UTF-8/types/Makefile
programs/localized/es_ES.UTF-8/palettes/Makefile
programs/localized/es_ES.UTF-8/msg/Makefile
programs/localized/es_ES.UTF-8/appmanager/Makefile
programs/localized/ja_JP.UTF-8/Makefile
programs/localized/ja_JP.UTF-8/app-defaults/Makefile
programs/localized/ja_JP.UTF-8/config/Makefile
programs/localized/ja_JP.UTF-8/backdrops/Makefile
programs/localized/ja_JP.UTF-8/types/Makefile
programs/localized/ja_JP.UTF-8/palettes/Makefile
programs/localized/ja_JP.UTF-8/msg/Makefile
programs/localized/ja_JP.UTF-8/appmanager/Makefile
programs/localized/zh_CN.UTF-8/Makefile
programs/localized/zh_CN.UTF-8/app-defaults/Makefile
programs/localized/zh_CN.UTF-8/config/Makefile
programs/localized/zh_CN.UTF-8/backdrops/Makefile
programs/localized/zh_CN.UTF-8/types/Makefile
programs/localized/zh_CN.UTF-8/palettes/Makefile
programs/localized/zh_CN.UTF-8/msg/Makefile
programs/localized/zh_CN.UTF-8/appmanager/Makefile
programs/localized/zh_TW.UTF-8/Makefile
programs/localized/zh_TW.UTF-8/app-defaults/Makefile
programs/localized/zh_TW.UTF-8/config/Makefile
programs/localized/zh_TW.UTF-8/backdrops/Makefile
programs/localized/zh_TW.UTF-8/types/Makefile
programs/localized/zh_TW.UTF-8/palettes/Makefile
programs/localized/zh_TW.UTF-8/msg/Makefile
programs/localized/zh_TW.UTF-8/appmanager/Makefile

doc/Makefile

doc/en_US.UTF-8/Makefile
doc/en_US.UTF-8/help/Makefile
doc/en_US.UTF-8/help/common/Desktop.hf
doc/en_US.UTF-8/help/common/DesktopIntro.hf
doc/en_US.UTF-8/man/Makefile
doc/en_US.UTF-8/guides/Makefile
doc/en_US.UTF-8/m-guides/Makefile

doc/de_DE.UTF-8/Makefile
doc/de_DE.UTF-8/guides/Makefile
doc/de_DE.UTF-8/help/Makefile
doc/de_DE.UTF-8/help/common/Desktop.hf
doc/de_DE.UTF-8/help/common/DesktopIntro.hf

doc/es_ES.UTF-8/Makefile
doc/es_ES.UTF-8/guides/Makefile
doc/es_ES.UTF-8/help/Makefile
doc/es_ES.UTF-8/help/common/Desktop.hf
doc/es_ES.UTF-8/help/common/DesktopIntro.hf

doc/fr_FR.UTF-8/Makefile
doc/fr_FR.UTF-8/guides/Makefile
doc/fr_FR.UTF-8/help/Makefile
doc/fr_FR.UTF-8/help/common/Desktop.hf
doc/fr_FR.UTF-8/help/common/DesktopIntro.hf

doc/it_IT.UTF-8/Makefile
doc/it_IT.UTF-8/guides/Makefile
doc/it_IT.UTF-8/help/Makefile
doc/it_IT.UTF-8/help/common/Desktop.hf
doc/it_IT.UTF-8/help/common/DesktopIntro.hf

doc/ja_JP.UTF-8/Makefile
doc/ja_JP.UTF-8/guides/Makefile
doc/ja_JP.UTF-8/help/Makefile
doc/ja_JP.UTF-8/help/common/Desktop.hf
doc/ja_JP.UTF-8/help/common/DesktopIntro.hf

include/Makefile

copyright
doc/common/help/HELPEnt.sgm
include/Dt/Dt.h
lib/tt/bin/ttauth/ttauth.man

contrib/desktopentry/cde.desktop
contrib/desktopentry/cde-xwayland.desktop
contrib/desktopentry/dtthemerestore.desktop
contrib/rc/systemd/dtlogin.service
contrib/rc/systemd/dtcmsd.service
contrib/rc/systemd/ttdbserverd.service
contrib/rc/sysv/dtlogin
contrib/rc/sysv/dtcmsd
contrib/rc/sysv/ttdbserverd
contrib/rc/openrc/dtlogin
contrib/rc/openrc/dtcmsd
contrib/rc/openrc/ttdbserverd
contrib/rc/runit/dtlogin.run
contrib/rc/runit/dtcmsd.run
contrib/rc/runit/ttdbserverd.run
contrib/rc/s6/dtlogin.run
contrib/rc/s6/dtcmsd.run
contrib/rc/s6/ttdbserverd.run
contrib/rc/dinit/dtlogin
contrib/rc/dinit/dtcmsd
contrib/rc/dinit/ttdbserverd
contrib/rc/freebsd/dtlogin
contrib/rc/freebsd/dtcmsd
contrib/rc/freebsd/ttdbserverd
contrib/rc/netbsd/dtlogin
contrib/rc/netbsd/dtcmsd
contrib/rc/netbsd/ttdbserverd
contrib/rc/openbsd/dtlogin
contrib/rc/openbsd/cmsd
contrib/rc/openbsd/ttdbserverd
contrib/rc/smf/dtlogin.xml
contrib/rc/smf/dtcmsd.xml
contrib/rc/smf/ttdbserverd.xml
contrib/rc/smf/svc-dtlogin
contrib/rc/smf/svc-dtcmsd
contrib/rc/smf/svc-ttdbserverd
contrib/xinetd/cmsd
contrib/xinetd/ttdbserver
contrib/desktop2dt/desktop2dt
])

AC_OUTPUT
