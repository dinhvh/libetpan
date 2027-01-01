#                                               -*- Autoconf -*-
# Process this file with autoconf to produce a configure script.

m4_define([maj_version], [2])
m4_define([min_version], [0])
m4_define([mic_version], [1])
m4_define([api_current], [27])
m4_define([api_revision], [1])
m4_define([api_compatibility], [27])
dnl API version
dnl 1. If you have changed any of the sources for this library, the revision
dnl    number must be incremented. This is a new revision of the current
dnl    interface.
dnl 2. If the interface has changed, then current must be incremented, and
dnl    revision reset to `0'. This is the first revision of a new interface.
dnl 3. If the new interface is a superset of the previous interface (that is,
dnl    if the previous interface has not been broken by the changes in this new
dnl    release), then age must be incremented. This release is backwards
dnl    compatible with the previous release.
dnl 4. If the new interface has removed elements with respect to the previous
dnl    interface, then you have broken backward compatibility and age must be
dnl    reset to `0'. This release has a new, but backwards incompatible
dnl    interface.
dnl age = api_current - api_compatiblity

AC_PREREQ(2.69)
AC_INIT([libetpan],[maj_version.min_version.mic_version],[libetpan-devel@lists.sourceforge.net])
AC_CONFIG_SRCDIR([src/main/libetpan_version.h.in])
AC_CONFIG_MACRO_DIR([m4])
AC_CONFIG_HEADERS([config.h])
AM_INIT_AUTOMAKE
AM_MAINTAINER_MODE
AC_CANONICAL_HOST

dnl Version major, minor and micro
VERSION_MAJOR=maj_version
VERSION_MINOR=min_version
VERSION_MICRO=mic_version

dnl required version of libcurl
libcurl_major_required=0
libcurl_minor_required=0

dnl API version
dnl 1. If you have changed any of the sources for this library, the revision
dnl    number must be incremented. This is a new revision of the current
dnl    interface.
dnl 2. If the interface has changed, then current must be incremented, and
dnl    revision reset to `0'. This is the first revision of a new interface.
dnl 3. If the new interface is a superset of the previous interface (that is,
dnl    if the previous interface has not been broken by the changes in this new
dnl    release), then age must be incremented. This release is backwards
dnl    compatible with the previous release.
dnl 4. If the new interface has removed elements with respect to the previous
dnl    interface, then you have broken backward compatibility and age must be
dnl    reset to `0'. This release has a new, but backwards incompatible
dnl    interface.
API_CURRENT=api_current
API_REVISION=api_revision
API_COMPATIBILITY=api_compatibility
AC_SUBST(API_CURRENT)
AC_SUBST(API_COMPATIBILITY)
AC_SUBST(API_REVISION)

API_AGE=$(expr "$API_CURRENT" - "$API_COMPATIBILITY")
API_VERSION="$API_CURRENT:$API_REVISION:$API_AGE"
AC_SUBST(API_VERSION)

dnl FIXME: This should be the git revision.
BUILD_REVISION=0
AC_SUBST(BUILD_REVISION)
BUILD_TIMESTAMP=$(date +'%Y-%m-%dT%H:%M%z')
AC_SUBST(BUILD_TIMESTAMP)
changequote(,)dnl 
BUILD_FILEVERSION=$(printf '%s\n' "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_MICRO}" | sed 's/\([0-9.]*\).*/\1./;s/\./,/g')
changequote([,])dnl
BUILD_FILEVERSION="${BUILD_FILEVERSION}${BUILD_REVISION}"
AC_SUBST(BUILD_FILEVERSION)

dnl Require pkg-config
m4_ifndef([PKG_PROG_PKG_CONFIG], [m4_fatal(["Missing pkg-config macros"])])
PKG_PROG_PKG_CONFIG

# Architecture specific.
have_w32_system=no
case "${host}" in
    *-mingw32*)
        have_w32_system=yes
	CFLAGS="$CFLAGS -mms-bitfields -I\${top_srcdir}/src/windows"
	## Currently we export all symbols indiscriminately.
	## Eventually, this can be limited to those which should be
	## exported (which helps to hide our internal mmap stubs, for
	## example), but before this can happen, the missing export
	## declarations have to be added to all header files.  Also, it
	## should first be verified that exporting data members from a
	## DLL is safe.  To reenable discriminate exports, uncomment
	## the following line and replace the "@ifdef _MSC_VER" around the
	## export/import declaration stuff in libetpan.h.in by
	## "@if WIN32".
	# CFLAGS="$CFLAGS -DLIBETPAN_DLL"
        # We use winsock2.
    	LIBS="$LIBS -lws2_32"
        ;;
    *)
	;;
esac
if test "x$have_w32_system" = xyes; then
   AC_DEFINE(HAVE_MINGW32_SYSTEM, 1, [Defined if we run on a W32 API based system])
fi
AM_CONDITIONAL([HAVE_MINGW32_SYSTEM], [test "x$have_w32_system" = xyes])

have_nsurlsession=no
case "${host}" in
    *-apple-darwin*)
        have_nsurlsession=yes
        AC_DEFINE([HAVE_NSURLSESSION], 1, [Define to use NSURLSession])
        LIBS="$LIBS -framework Foundation"
        ;;
esac
AM_CONDITIONAL([HAVE_NSURLSESSION], [test "x$have_nsurlsession" = xyes])

# Check the C compiler.
AC_PROG_CC
AC_PROG_CXX
AC_PROG_OBJC

# Compiler flags.
AC_ARG_ENABLE(debug, [AS_HELP_STRING([--enable-debug], [setup flags (gcc) for debugging (default=no)])],
if test "x$enable_debug" = xyes; then
  CFLAGS="$CFLAGS -O2 -g"
fi
CPPFLAGS="$CPPFLAGS -DDEBUG"
LDFLAGS="$LDFLAGS",)
AC_ARG_ENABLE(optim, [AS_HELP_STRING([--enable-optim], [setup flags (gcc) for optimizations (default=no)])],
if test "x$enable_debug" != "xyes" ; then
  if test "x$GCC" = xyes; then
    CFLAGS="$CFLAGS -O2 -ffast-math -funroll-loops -g0"
  fi
  CPPFLAGS="$CPPFLAGS"
  LDFLAGS="$LDFLAGS -s"
else
  AC_MSG_WARN([enable-optim and enable-debug are incompatible -- disabling optimizations])
fi,)
if test "x$GCC" = xyes; then
  CFLAGS="$CFLAGS -W -Wall"
fi
AC_ARG_ENABLE(syntax, [AS_HELP_STRING([--enable-unstrict-syntax], [be lazy on syntax checking for protocols (default=no)])], , [AC_DEFINE(UNSTRICT_SYNTAX, 1, [Define to be lazy on protocol syntax])])

AH_VERBATIM([CONFIG_H_FIRST], [#ifndef LIBETPAN_CONFIG_H_INCLUDED
#define LIBETPAN_CONFIG_H_INCLUDED

/* Check for Linux's /usr/include/features.h
 */
#ifdef _FEATURES_H
#  error  config.h must be first file included
#endif])
AH_BOTTOM([#endif /* LIBETPAN_CONFIG_H_INCLUDED */])

AC_C_INLINE

# Checks for programs.
LT_INIT([disable-static win32-dll])
LT_PROG_RC
LT_LANG(Windows Resource)
AC_PROG_MKDIR_P

dnl Can't use AC_PROG_INSTALL
INSTALL='$(SHELL) $(top_srcdir)/install-sh -c'
AC_SUBST(INSTALL)

# Checks for header files.
AC_CHECK_HEADERS([stddef.h stdio.h stdlib.h string.h strings.h wchar.h])
AC_CHECK_HEADERS(fcntl.h unistd.h ctype.h sys/types.h sys/stat.h sys/mman.h limits.h)
AC_CHECK_HEADERS(netdb.h netinet/in.h sys/socket.h)
AC_CHECK_HEADERS(sys/param.h sys/select.h inttypes.h)
AC_CHECK_HEADERS(arpa/inet.h winsock2.h)


AC_ARG_WITH([poll], use poll intead of select, use_poll=yes, use_poll=no)

if test "x$use_poll" = "xyes"; then
  AC_CHECK_HEADERS(sys/poll.h, [AC_DEFINE([USE_POLL], 1, [use poll instead of select])])
else
  echo "poll using is off"
fi


# Checks for typedefs, structures, and compiler characteristics.

# Checks for library functions.
AC_FUNC_MMAP

dnl Network libs
AC_CHECK_FUNC(connect, checksocket=no, checksocket=yes)
if test "x$checksocket" = "xyes"; then 
case "x$LIBS" in
 *-lsocket*);;
 *) AC_CHECK_LIB(socket, connect) ;;
esac
fi
AC_CHECK_FUNC(inet_ntoa, checknsl=no, checknsl=yes)
if test "x$checknsl" = "xyes"; then 
case "x$LIBS" in
 *-lnsl*);;
 *) AC_CHECK_LIB(nsl, inet_ntoa) ;;
esac
fi

AC_CHECK_FUNC(setenv, AC_DEFINE(HAVE_SETENV, 1, [Define to use setenv]),)

# Check for getopt_long; if not found, use included source.
AC_CHECK_FUNCS([getopt_long], has_getopt_long=no, has_getopt_long=yes)
if test "x$has_getoptlong" = "xyes"; then
  AC_DEFINE([HAVE_GETOPT_LONG], 1, [Define to use getopt_long])
fi

dnl OpenSSL -- very primitive right now
AC_ARG_WITH(openssl, [AS_HELP_STRING([--with-openssl[=DIR]], [include OpenSSL support (default=auto)])],
            [], [with_openssl=yes])
if test "x$with_openssl" != "xno"; then
  OCPPFLAGS="$CPPFLAGS"
  OLDFLAGS="$LDFLAGS"
  if test "x$with_openssl" != "xyes" ; then
    CPPFLAGS="$CPPFLAGS -I$with_openssl/include"
    LDFLAGS="$LDFLAGS -L$with_openssl/lib"
  fi
  with_openssl=no
  SSLLIBS=""
  AC_CHECK_HEADER(openssl/ssl.h, [
   AC_CHECK_LIB(rsaref, main, [SSLLIBS="-lrsaref"])
   AC_CHECK_LIB(crypto, main, [SSLLIBS="-lcrypto $SSLLIBS"], [], [$SSLLIBS])
   AC_CHECK_LIB(ssl, SSL_CTX_new, with_openssl=yes, [], [$SSLLIBS])])
  if test "x$with_openssl" != "xyes"; then
    CPPFLAGS="$OCPPFLAGS"
    LDFLAGS="$OLDFLAGS"
  fi
fi
if test "x$with_openssl" = "xyes"; then
  AC_DEFINE([HAVE_OPENSSL], 1, [Define if OpenSSL is available])
  SSLLIBS="-lssl $SSLLIBS"
else
  SSLLIBS=""
fi
AC_SUBST(SSLLIBS)

dnl S/MIME backend
AC_ARG_WITH(smime, [AS_HELP_STRING([--with-smime[=auto|openssl|apple|no]],
            [include low-level S/MIME support (default=auto)])],
            [], [with_smime=auto])
SMIMELIBS=""
case "x$with_smime" in
  xauto)
    case "${host}" in
      *-apple-darwin*)
        with_smime=apple
        ;;
      *)
        if test "x$with_openssl" = "xyes"; then
          with_smime=openssl
        else
          with_smime=no
        fi
        ;;
    esac
    ;;
  xyes)
    if test "x$with_openssl" = "xyes"; then
      with_smime=openssl
    else
      with_smime=no
    fi
    ;;
  xopenssl|xapple|xno)
    ;;
  *)
    AC_MSG_ERROR([unknown S/MIME backend: $with_smime])
    ;;
esac

if test "x$with_smime" = "xopenssl"; then
  if test "x$with_openssl" != "xyes"; then
    AC_MSG_ERROR([--with-smime=openssl requires OpenSSL support])
  fi
  AC_CHECK_HEADER([openssl/cms.h], [],
      [AC_MSG_ERROR([--with-smime=openssl requires OpenSSL CMS headers])])
  AC_CHECK_LIB([crypto], [CMS_sign], [],
      [AC_MSG_ERROR([--with-smime=openssl requires OpenSSL CMS APIs])],
      [$SSLLIBS])
  AC_DEFINE([USE_SMIME_OPENSSL], 1, [Define to use OpenSSL for S/MIME])
fi

if test "x$with_smime" = "xapple"; then
  case "${host}" in
    *-apple-darwin*)
      AC_DEFINE([USE_SMIME_APPLE], 1,
                [Define to use Apple Security.framework for S/MIME])
      SMIMELIBS="-framework Security -framework CoreFoundation"
      ;;
    *)
      AC_MSG_ERROR([--with-smime=apple is only supported on macOS])
      ;;
  esac
fi
AC_SUBST(SMIMELIBS)

dnl OpenPGP backend
AC_ARG_WITH([rnp], [AS_HELP_STRING([--with-rnp[=auto|yes|no]],
            [include low-level OpenPGP RNP backend support (default=auto)])],
            [], [with_rnp=auto])
RNP_CFLAGS=""
RNP_LIBS=""
if test "x$with_rnp" != "xno"; then
  PKG_CHECK_MODULES([RNP], [librnp],
    [with_rnp=yes],
    [if test "x$with_rnp" = "xyes"; then
       AC_MSG_ERROR([RNP support requested but librnp was not found])
     else
       with_rnp=no
     fi])
  if test "x$with_rnp" = "xyes"; then
    AC_DEFINE([USE_PGP_RNP], 1, [Define to use RNP for OpenPGP])
  fi
fi
AC_SUBST(RNP_CFLAGS)
AC_SUBST(RNP_LIBS)
AM_CONDITIONAL([HAVE_RNP], [test "x$with_rnp" = "xyes"])

dnl GNUTLS
AC_ARG_WITH(gnutls, [AS_HELP_STRING([--with-gnutls[=DIR]], [include GnuTLS support (default=auto)])],
            [], [with_gnutls=no])
if test "x$with_gnutls" != "xno"; then
  OCPPFLAGS="$CPPFLAGS"
  OLDFLAGS="$LDFLAGS"
  if test "x$with_gnutls" != "xyes" ; then
    CPPFLAGS="$CPPFLAGS -I$with_gnutls/include"
    LDFLAGS="$LDFLAGS -L$with_gnutls/lib"
  fi
  GNUTLSLIB=""
  AC_CHECK_HEADER(gnutls/gnutls.h, [
   AC_CHECK_LIB(gnutls, gnutls_global_deinit, with_gnutls=yes, [GNUTLSLIB="-lgnutls"])
  ])
  if test "x$with_gnutls" != "xyes"; then
   CPPFLAGS="$OCPPFLAGS"
   LDFLAGS="$OLDFLAGS"
  fi
fi
if test "x$with_gnutls" = "xyes"; then
  AC_DEFINE([HAVE_GNUTLS], 1, [Define if GnuTLS is available])
  dnl GnuTLS owns its crypto dependencies; modern releases use nettle.
  GNUTLSLIB="-lgnutls"
else
  GNUTLSLIB=""
fi
AC_SUBST(GNUTLSLIB)

if test "x$with_openssl" = "xno"; then
   if test "x$with_gnutls" = "xno"; then
      AC_MSG_WARN([OpenSSL support disabled.])
   fi
fi

dnl iconv
LIBICONV=""

AC_ARG_ENABLE(iconv, [AS_HELP_STRING([--disable-iconv], [make a version not using iconv])],
		[enable_iconv=$enableval], [enable_iconv=yes])
AS_CASE([$enable_iconv], [yes|no], [],
        [AC_MSG_ERROR([--enable-iconv accepts only yes or no])])
if test "x$enable_iconv" = xyes; then
   dnl get prototype
   AC_CHECK_HEADER(iconv.h, [ICONV_HEADER=1], [ICONV_HEADER=0])
   
   ICONV_PROTO=no
   AC_MSG_CHECKING([checking iconv() prototype])
   if test "x$ICONV_HEADER" = x1 ; then
     SAVED_CPPFLAGS="$CPPFLAGS"
     CPPFLAGS="-std=c99 $CPPFLAGS"
     AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <iconv.h>
       size_t iconv (iconv_t cd, char ** restrict inbuf,
                     size_t * restrict inbytesleft,
                     char ** restrict outbuf,
                     size_t * restrict outbytesleft);]], [[]])],
       [ICONV_PROTO=noconst],
       [])
     AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <iconv.h>
       size_t iconv (iconv_t cd, const char ** restrict inbuf,
                     size_t * restrict inbytesleft,
                     char ** restrict outbuf,
                     size_t * restrict outbytesleft);]], [[]])],
       [ICONV_PROTO=const],
       [])
     CPPFLAGS="$SAVED_CPPFLAGS"
   fi

   dnl try to link
   ICONV_LINKED=NO
   if test "x$ICONV_PROTO" != xno ; then
     AC_MSG_RESULT([ok])
     
     AC_MSG_CHECKING([for iconv])
     
     ICONV_LINKED=0
     AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <stdlib.h>
#include <iconv.h>]],
       [[iconv_t cd = iconv_open("","");
        iconv(cd,NULL,NULL,NULL,NULL);
        iconv_close(cd);]])],
       [ICONV_LINKED=1],
       [])
     saved_LIBS="$LIBS"
     for lib in iconv ; do
       if test "x$ICONV_LINKED" = "x0" ; then
	 LIBS="-l$lib"
         AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <stdlib.h>
#include <iconv.h>]],
         [[iconv_t cd = iconv_open("","");
          iconv(cd,NULL,NULL,NULL,NULL);
          iconv_close(cd);]])],
         [LIBICONV="$LIBS" ; ICONV_LINKED=1],
         [])
       fi
     done
     LIBS="$saved_LIBS"
     
     if test "x$ICONV_LINKED" = "x1" ; then
       AC_MSG_RESULT([found])
     else
       AC_MSG_RESULT([not found])
     fi
   else
     AC_MSG_RESULT([failed])
   fi

   if test "x$ICONV_LINKED" = "x1" ; then
     AC_DEFINE(HAVE_ICONV, 1, [Define if you have the iconv() function.])
   fi
   
   ICONV_PROTO_CONST=0
   if test "x$ICONV_PROTO" = "xconst" ; then
     AC_DEFINE_UNQUOTED(HAVE_ICONV_PROTO_CONST, 1,
       [prototype of iconv() has const parameters])
   fi
fi
AC_SUBST(LIBICONV)

dnl CoreFoundation charset conversion
COREFOUNDATIONLIB=""
CFNETWORKLIB=""
case "${host_os}" in
  darwin*)
    SAVED_LIBS="$LIBS"
    LIBS="$LIBS -framework CFNetwork -framework Security -framework CoreFoundation"
    AC_LINK_IFELSE([AC_LANG_PROGRAM(
      [[#include <CFNetwork/CFNetwork.h>
        #include <Security/Security.h>]],
      [[CFReadStreamRef stream = NULL;
        SecTrustRef trust = NULL;
        return stream != NULL || trust != NULL;]])],
      [AC_DEFINE(HAVE_CFNETWORK, 1,
         [Define if you have Apple CFNetwork.])
       CFNETWORKLIB="-framework CFNetwork -framework Security -framework CoreFoundation"])
    LIBS="$SAVED_LIBS"

    SAVED_LIBS="$LIBS"
    LIBS="$LIBS -framework CoreFoundation"
    AC_LINK_IFELSE([AC_LANG_PROGRAM(
      [[#include <CoreFoundation/CoreFoundation.h>]],
      [[CFStringEncoding encoding =
          CFStringConvertIANACharSetNameToEncoding(CFSTR("utf-8"));
        return encoding == kCFStringEncodingInvalidId;]])],
      [AC_DEFINE(HAVE_COREFOUNDATION_CHARCONV, 1,
         [Define if you have CoreFoundation charset conversion.])
       COREFOUNDATIONLIB="-framework CoreFoundation"])
    LIBS="$SAVED_LIBS"
    ;;
esac
AC_SUBST(COREFOUNDATIONLIB)
AC_SUBST(CFNETWORKLIB)

dnl ICU
ICULIB=""
ICUCPPFLAGS=""
ICU_PKGCONFIG=""

AC_ARG_WITH(icu, [AS_HELP_STRING([--with-icu], [use ICU for Japanese charsets, or all charsets with --disable-iconv (default=auto)])],
            [], [with_icu=auto])
if test "x$with_icu" != "xno"; then
  PKG_CHECK_MODULES([ICU], [icu-uc],
    [with_icu=yes],
    [if test "x$with_icu" = "xyes"; then
       AC_MSG_ERROR([ICU support requested but icu-uc was not found])
     else
       with_icu=no
     fi])
  if test "x$with_icu" = "xyes"; then
    SAVED_CPPFLAGS="$CPPFLAGS"
    SAVED_LIBS="$LIBS"
    CPPFLAGS="$CPPFLAGS $ICU_CFLAGS"
    LIBS="$LIBS $ICU_LIBS"
    AC_CHECK_HEADERS([unicode/ucnv.h unicode/ustring.h],
      [],
      [AC_MSG_ERROR([ICU headers are missing])])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <unicode/ucnv.h>]],
      [[UErrorCode err = U_ZERO_ERROR;
        UConverter * conv = ucnv_open("UTF-8", &err);
        if (conv != NULL) ucnv_close(conv);
        return U_FAILURE(err);]])],
      [AC_DEFINE(HAVE_ICU, 1, [Define if you have ICU charset conversion.])
       ICUCPPFLAGS="$ICU_CFLAGS"
       ICU_PKGCONFIG="icu-uc"
       ICULIB="$ICU_LIBS"],
      [AC_MSG_ERROR([ICU libraries are missing])])
    CPPFLAGS="$SAVED_CPPFLAGS"
    LIBS="$SAVED_LIBS"
  fi
fi
AC_SUBST(ICUCPPFLAGS)
AC_SUBST(ICULIB)
AC_SUBST(ICU_PKGCONFIG)
AC_MSG_NOTICE([charset conversion: iconv=${ICONV_LINKED:-disabled}, ICU=$with_icu])

dnl Berkeley DB

DBVERS=0
DBLINKED=0
DBLIB=""

AC_ARG_ENABLE(db, [AS_HELP_STRING([--disable-db], [disable Berkeley DB (default=try to detect DB)])],[enable_db=$enableval],[enable_db=yes])
AC_ARG_ENABLE(lmdb, [AS_HELP_STRING([--enable-lmdb], [enable lmdb as cache DB instead of BerkeleyDB (default=disable)])],[enable_lmdb=$enableval],[enable_lmdb=no])

if test "x$enable_lmdb" = "xyes"; then
   AC_CHECK_HEADER(lmdb.h, [LMDB="yes"])
   if test "x$LMDB" = "x"; then
     AC_MSG_WARN(lmdb.h not found cache support disabled)
   else
     AC_CHECK_LIB(lmdb, mdb_env_create, [DBLIB="-llmdb"; DBLINKED=1], [])
     if test "x$DBLINKED" = x1; then
       AC_DEFINE([LMDB], [1], [Enable support for lmdb cache])
       enable_db="no"
     else
       AC_MSG_WARN(liblmdb not found cache support disabled)
     fi
   fi
dnl Check for a presence of Berkeley DB header
elif test "x$enable_db" != "xyes"; then
   AC_MSG_WARN(cache support disabled)
else
   AC_CHECK_HEADER(db.h, [DB_HEADER=1], [DB_HEADER=0])
fi

if test "x$DB_HEADER" = "x1"; then
dnl Check for version of Berkeley DB
  AC_MSG_CHECKING([version of Berkeley DB])

dnl check for version 3 and above
  AC_COMPILE_IFELSE(
    [AC_LANG_PROGRAM([[#include <db.h>]],
    [[#if DB_VERSION_MAJOR < 3
    #error DB version 3 or above needed
    #endif]])],
    [DBVERS=3],
    [])

dnl check for version 2
  if test "x$DBVERS" = "x0"; then
     AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <db.h>]],
       [[#if DB_VERSION_MAJOR != 2
       #error DB version 2 needed
       #endif]])],
       [DBVERS=2],
       [])
  fi

  if test "x$DBVERS" = "x0"; then
dnl assume version 1
    DBVERS=1
  fi

dnl test linkage with Berkeley DB

dnl Look for db3 or superior with db_create call
  case "$DBVERS" in
    3)
    AC_MSG_RESULT([version 3.x or above])
    for lib in db-6.0 db-5.3 db-5.1 db-5.0 db-4.8 db-4.7 db-4.6 db-4.5 db-4.4 db-4.3 db-4.2 db-4.1 db-4.0 db-4 db4 db-3.2 db-3 db3 db; do
      if test "x$DBLINKED" = "x0"; then
dnl        AC_CHECK_LIB($lib, db_create, [DBLIB="-l$lib"; DBLINKED=1], [])
dnl installations of libdb4 function names are defined in db.h
dnl to other symbols
        AC_MSG_CHECKING([for db_create() in -l$lib])
	LIBS="-l$lib"
	AC_LINK_IFELSE(
	   [AC_LANG_PROGRAM([[#include <db.h>]],
	   [[db_create(0,0,0)]])],
	   [DBLIB="-l$lib"; DBLINKED=1; AC_MSG_RESULT([found])],
	   [AC_MSG_RESULT([not found])])
      fi
    done
    LIBS=""
    ;;

dnl Look for db2 with db_open call
    2)
    AC_MSG_RESULT([version 2.x])
    for lib in db2 db; do
      if test "x$DBLINKED" = "x0"; then 
        AC_CHECK_LIB($lib, db_open, [DBLIB="-l$lib"; DBLINKED=1], [])
      fi
    done
    ;;

    *)
dnl Look for db1 with dbopen call in -ldb or in libc (bsds)
    AC_MSG_RESULT([version 1.x])
    AC_CHECK_FUNC(dbopen, [DBLINKED=1], [])
    for lib in db-1 db1 db; do
      if test "x$DBLINKED" = "x0"; then
        AC_CHECK_LIB($lib, dbopen, [DBLIB="-l$lib"; DBLINKED=1], [])
      fi
    done
    ;;
dnl fi
  esac
fi

if test "x$DBLINKED" = "x0"; then
  DBVERS=0
  if test "x$enable_db" = "xyes"; then
    AC_MSG_WARN(cache support disabled (Berkeley DB is missing).)
  fi
fi

AC_DEFINE_UNQUOTED(DBVERS, $DBVERS,
  [Define to detected Berkeley DB major version number])
AC_SUBST(DBLIB)

dnl Threading support, if enabled
AC_ARG_ENABLE(threads, [AS_HELP_STRING([--disable-threads], [do not include multithreading support using pthread])],,[enable_threads=yes])
AC_ARG_ENABLE(windows-threads, [AS_HELP_STRING([--enable-windows-threads], [include multithreading support using windows threads])],[enable_windows_threads=yes],)

if test "x$enable_windows_threads" = "xyes"; then
  AC_CHECK_HEADERS(pthread.h, [], [])
  AC_DEFINE([LIBETPAN_REENTRANT], 1, [Define to include multithreading support])
  LIBSUFFIX=
  REENTRANT=1
elif test "x$enable_threads" = "xyes"; then
  dnl Try to find a good CFLAGS/LDFLAGS for pthreads
  AC_CHECK_HEADERS(pthread.h, [], [AC_MSG_ERROR([pthread support required])])
  CPPFLAGS="$CPPFLAGS -D_REENTRANT"
  checkpthread=yes

  AC_MSG_CHECKING([for pthread_create with libc])
  AC_LINK_IFELSE([AC_LANG_PROGRAM([[char pthread_create(void);]], [[pthread_create();]])],
                  [pthflag=yes; checkpthread=no], 
                  [pthflag=no])
  AC_MSG_RESULT([$pthflag])

  for flag in "pthreads" "pthread"; do
    if test "x$checkpthread" = "xyes"; then
      AC_MSG_CHECKING([for pthread_create with -$flag])
      OLDLIBS="$LIBS"
      LIBS="$LIBS -$flag"
      AC_LINK_IFELSE([AC_LANG_PROGRAM([[]], [[pthread_create();]])],
                      [pthflag=yes; checkpthread=no], 
                      [pthflag=no; LIBS="$OLDLIBS"])
      AC_MSG_RESULT([$pthflag])
    fi
  done

  # pthreadGC2 is provided by pthreads-w32 on mingw32 platforms.
  for lib in "c_r" "pthread" "pthreadGC2" ; do
    if test "x$checkpthread" = "xyes"; then
       case "x$LIBS" in
          *-l$lib*);;
          *) AC_CHECK_LIB($lib, pthread_create, [LIBS="$LIBS -l$lib"; checkpthread=no]) ;;
       esac
    fi
  done

  if test "x$checkpthread" = "xyes"; then
    AC_CHECK_FUNC(pthread_create, checkpthread=no)
    text "x$checkpthread" = "xyes" && AC_MSG_ERROR([pthread library required])
  fi
  AC_DEFINE([LIBETPAN_REENTRANT], 1, [Define to include multithreading support])
  LIBSUFFIX=
  REENTRANT=1
else
  REENTRANT=0
  LIBSUFFIX=-no-mt
fi
AC_SUBST(LIBSUFFIX)
AC_SUBST(REENTRANT)

dnl liblockfile on debian systems
AC_ARG_ENABLE(lockfile, [AS_HELP_STRING([--disable-lockfile], [do not use liblockfile for locking mailboxes])])
if test "x$enable_lockfile" != "xno"; then
  AC_CHECK_LIB(lockfile, lockfile_create,, [
    if test "x$enable_lockfile" = "xyes"; then
      AC_MSG_ERROR([liblockfile not found])
    fi ])
fi

AC_DEFINE_UNQUOTED(LIBETPAN_VERSION_MAJOR, $VERSION_MAJOR,
  [Define this to the major version of libEtPan])
AC_DEFINE_UNQUOTED(LIBETPAN_VERSION_MINOR, $VERSION_MINOR,
  [Define this to the minor version of libEtPan])
AC_DEFINE_UNQUOTED(LIBETPAN_VERSION_MICRO, $VERSION_MICRO,
  [Define this to the micro version of libEtPan])
AC_SUBST(VERSION_MAJOR)
AC_SUBST(VERSION_MINOR)
AC_SUBST(VERSION_MICRO)

dnl Cyrus SASL
AC_ARG_WITH(sasl, [AS_HELP_STRING([--with-sasl[=DIR]], [include SASL support (default=auto)])],
            [], [with_sasl=yes])
if test "x$with_sasl" != "xno"; then
  OCPPFLAGS="$CPPFLAGS"
  OLDFLAGS="$LDFLAGS"
  if test "x$with_sasl" != "xyes" ; then
    CPPFLAGS="$CPPFLAGS -I$with_sasl/include"
    LDFLAGS="$LDFLAGS -L$with_sasl/lib"
  fi
  with_sasl=no
  SASLLIBS="$SSLLIBS"
  AC_CHECK_HEADER(sasl/sasl.h, [
   AC_CHECK_LIB(sasl2, sasl_client_init, with_sasl=yes, [], [$SASLLIBS])])
  if test "x$with_sasl" != "xyes"; then
    CPPFLAGS="$OCPPFLAGS"
    LDFLAGS="$OLDFLAGS"
  fi
fi
if test "x$with_sasl" = "xyes"; then
  AC_DEFINE([USE_SASL], 1, [Define to use SASL])
  SASLLIBS="-lsasl2 $SASLLIBS"
else
  AC_MSG_WARN([SASL support disabled.])
  SASLLIBS=""
fi
AC_SUBST(SASLLIBS)

dnl IPv6 support
enable_ipv6=maybe
AC_ARG_ENABLE(ipv6, AS_HELP_STRING([--enable-ipv6], [enable IPv6 support]), enable_ipv6=$enableval)
AC_MSG_CHECKING([whether to use IPv6])
AC_MSG_RESULT([$enable_ipv6])
if test "x$enable_ipv6" != "xno"; then
  dnl check for IPv6 support
  AC_MSG_CHECKING([for IPv6 support])
  AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#define INET6
            #include <sys/types.h>
            #include <netinet/in.h>]],
         [[int x = IPPROTO_IPV6; struct in6_addr a;]])],
         ipv6_support=yes, ipv6_support=no)
  AC_MSG_RESULT([$ipv6_support])

  if test "x$ipv6_support" = "xno"; then
    if test "x$enable_ipv6" = "xyes"; then
      AC_MSG_ERROR([cannot enable IPv6 support]) 
    fi
  else
    AC_DEFINE(HAVE_IPV6, 1, [Define to enable IPv6 support.])

    dnl check for getaddrinfo and freeaddrinfo function presence
    for func in "getaddrinfo" "freeaddrinfo"; do
      AC_MSG_CHECKING([for $func])
      AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <sys/socket.h>
                   #include <netdb.h>]],
                      [[(void)$func;]])],
                      [func_present=yes],
                      [func_present=no])
      AC_MSG_RESULT([$func_present])

      if test "x$func_present" = "xno"; then
        AC_MSG_ERROR([$func function required for IPv6 support])
      fi
    done
  fi
fi

dnl libcurl

libcurl=no
AC_ARG_WITH(curl, [AS_HELP_STRING([--with-curl[=DIR]], [curl install directory (default=auto)])],
            [], [with_curl=auto])
if test "x$with_curl" = "xno"; then
  :
elif test "x$with_curl" != "xauto"; then
  OCPPFLAGS="$CPPFLAGS"
  OLDFLAGS="$LDFLAGS"
  OLIBS="$LIBS"
  if test "x$with_curl" != "xyes" ; then
    CPPFLAGS="$CPPFLAGS -I$with_curl/include"
    LDFLAGS="$LDFLAGS -L$with_curl/lib"
    LIBS="$LIBS -lcurl -lz"
  fi
  AC_CHECK_HEADER(curl/curl.h, [libcurl=yes])
  if test "x$libcurl" = "xyes"; then
      AC_MSG_CHECKING([whether with-curl compiles and links fine])
      AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <curl/curl.h>]], [[curl_easy_init();]])], [libcurl=yes], [libcurl=no])
      AC_MSG_RESULT([$libcurl])
  fi
   if test "x$libcurl" = "xno"; then
      CPPFLAGS="$OCPPFLAGS"
      LDFLAGS="$OLDFLAGS"
      LIBS="$OLIBS"
   fi
else
  AC_PATH_PROG(libcurlconfig, [curl-config])
  if test "x$libcurlconfig" != "x"; then
      libcurl_cflags=$("${libcurlconfig}" --cflags 2>/dev/null)
      CPPFLAGS="$CPPFLAGS $libcurl_cflags"
      AC_CHECK_HEADER(curl/curl.h, [libcurl=yes])
      if test "x$libcurl" = "xyes"; then
          AC_MSG_CHECKING([whether curl-config hints compiles and links fine])
          OLDFLAGS="$LDFLAGS"
          OLIBS="$LIBS"
          libcurl_libs=$("${libcurlconfig}" --libs 2>/dev/null)
          LIBS="$LIBS $libcurl_libs"
          AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <curl/curl.h>]], [[curl_easy_init();]])], [libcurl=yes], [libcurl=no])
          AC_MSG_RESULT([$libcurl])
          if test "x$libcurl" = "xno"; then
              LDFLAGS="$OLDFLAGS"
              LIBS="$OLIBS"
          fi
      fi
      
      libcurl_major_version=$("${libcurlconfig}" --version | \
          sed 's/^.* \([[0-9]]*\)\.\([[0-9]]*\).*$/\1/')
      libcurl_minor_version=$("${libcurlconfig}" --version | \
          sed 's/^.* \([[0-9]]*\)\.\([[0-9]]*\).*$/\2/')
      if test "$libcurl_major_version" -lt "$libcurl_major_required" ; then
          libcurl=no
      fi
      if test "$libcurl_major_version" -eq "$libcurl_major_required" ; then
          if test "$libcurl_minor_version" -lt "$libcurl_minor_required" ; then
              libcurl=no
          fi
      fi
  fi
fi

if test "x$libcurl" = "xyes" ; then
  AC_DEFINE([HAVE_CURL], 1, [Define to use curl])
fi
AM_CONDITIONAL([HAVE_CURL], [test "x$libcurl" = "xyes"])

dnl JSON
AC_ARG_WITH([json],
  [AS_HELP_STRING([--with-json],
    [include JSON-C backed JSON support @<:@default=auto@:>@])],
  [], [with_json=auto])

have_json=no
AS_IF([test "x$with_json" != xno], [
  PKG_CHECK_MODULES([JSON_C], [json-c >= 0.14],
    [have_json=yes],
    [AS_IF([test "x$with_json" = xyes],
      [AC_MSG_ERROR([JSON-C support requested but json-c >= 0.14 was not found])],
      [have_json=no])])
])
AS_IF([test "x$have_json" = xyes],
  [AC_DEFINE([HAVE_JSON], [1], [Define to include JSON-C backed JSON support])])
AM_CONDITIONAL([HAVE_JSON], [test "x$have_json" = xyes])

dnl JMAP
AC_ARG_WITH([jmap],
  [AS_HELP_STRING([--with-jmap],
    [include low-level JMAP support using JSON-C and an HTTP backend @<:@default=auto@:>@])],
  [], [with_jmap=auto])

have_jmap=no
AS_IF([test "x$with_jmap" != xno], [
  AS_IF([test "x$have_json" != xyes], [
    AS_IF([test "x$with_jmap" = xyes],
      [AC_MSG_ERROR([JMAP support requested but JSON support was not found])],
      [have_jmap=no])
  ], [test "x$libcurl" = xyes || test "x$have_nsurlsession" = xyes], [
    have_jmap=yes
  ], [
    AS_IF([test "x$with_jmap" = xyes],
      [AC_MSG_ERROR([JMAP support requested but no HTTP backend was found])],
      [have_jmap=no])
  ])
])
AS_IF([test "x$have_jmap" = xyes],
  [AC_DEFINE([HAVE_JMAP], [1], [Define to include low-level JMAP support])])
AM_CONDITIONAL([HAVE_JMAP], [test "x$have_jmap" = xyes])

dnl RSS/Atom feed support
AC_ARG_WITH([feed],
  [AS_HELP_STRING([--with-feed],
    [include RSS/Atom feed support using libxml2 @<:@default=auto@:>@])],
  [], [with_feed=auto])

have_feed=no
AS_IF([test "x$with_feed" != xno], [
  PKG_CHECK_MODULES([LIBXML2], [libxml-2.0],
    [have_feed=yes],
    [AS_IF([test "x$with_feed" = xyes],
      [AC_MSG_ERROR([feed support requested but libxml2 was not found])],
      [have_feed=no])])
])
AS_IF([test "x$have_feed" = xyes],
  [AC_DEFINE([HAVE_FEED], [1], [Define to include RSS/Atom feed support])])
AM_CONDITIONAL([HAVE_FEED], [test "x$have_feed" = xyes])

AC_ARG_WITH([zlib],
  [AS_HELP_STRING([--with-zlib],
    [include classes for streaming compressed data in and out @<:@default=check@:>@])],
  [],[with_zlib=check])

# Check for zlib.
HAVE_ZLIB=0
AS_IF([test "$with_zlib" != no], [
  AC_MSG_CHECKING([zlib version])

  # First check the zlib header version.
  AC_COMPILE_IFELSE(
    [AC_LANG_PROGRAM([[
        #include <zlib.h>
        #if !defined(ZLIB_VERNUM) || (ZLIB_VERNUM < 0x1204)
        # error zlib version too old
        #endif
        ]], [])], [
    AC_MSG_RESULT([ok (1.2.0.4 or later)])

    # Also need to add -lz to the linker flags and make sure this succeeds.
    AC_SEARCH_LIBS([zlibVersion], [z], [
      AC_DEFINE([HAVE_ZLIB], [1], [Enable classes using zlib compression.])
      HAVE_ZLIB=1
      LDFLAGS="$LDFLAGS -lz"
    ], [
      AS_IF([test "$with_zlib" != check], [
        AC_MSG_FAILURE([--with-zlib was given, but no working zlib library was found])
      ])
    ])
  ], [
    AS_IF([test "$with_zlib" = check], [
      AC_MSG_RESULT([headers missing or too old (requires 1.2.0.4)])
    ], [
      AC_MSG_FAILURE([--with-zlib was given, but zlib headers were not present or were too old (requires 1.2.0.4)])
    ])
  ])
])
AM_CONDITIONAL([HAVE_ZLIB], [test "x$HAVE_ZLIB" = x1])

dnl Version
VERSION="$VERSION_MAJOR.$VERSION_MINOR.$VERSION_MICRO"
test -d .git && VERSION="$VERSION-dev-$(date +'%Y%m%d')"
AC_DEFINE_UNQUOTED(LIBETPAN_VERSION, "$VERSION",
  [Define this to the version of libEtPan])
AC_SUBST(VERSION)

# Further checks.

AC_CONFIG_FILES(Makefile
		build-windows/Makefile
                include/Makefile
                src/Makefile
		src/bsd/Makefile
		src/windows/Makefile
		src/data-types/Makefile
		src/low-level/Makefile
		src/low-level/activesync/Makefile
		src/low-level/feed/Makefile
		src/low-level/gmail/Makefile
		src/low-level/imap/Makefile
		src/low-level/jmap/Makefile
		src/low-level/imf/Makefile
		src/low-level/maildir/Makefile
		src/low-level/mbox/Makefile
		src/low-level/mh/Makefile
		src/low-level/mime/Makefile
		src/low-level/nntp/Makefile
		src/low-level/pgp/Makefile
		src/low-level/pop3/Makefile
		src/low-level/smime/Makefile
		src/low-level/smtp/Makefile
		src/driver/Makefile
		src/driver/implementation/Makefile
		src/driver/implementation/data-message/Makefile
		src/driver/implementation/db/Makefile
		src/driver/implementation/feed/Makefile
		src/driver/implementation/hotmail/Makefile
		src/driver/implementation/imap/Makefile
		src/driver/implementation/maildir/Makefile
		src/driver/implementation/mbox/Makefile
		src/driver/implementation/mh/Makefile
		src/driver/implementation/mime-message/Makefile
		src/driver/implementation/nntp/Makefile
		src/driver/implementation/pop3/Makefile
		src/driver/interface/Makefile
		src/driver/tools/Makefile
		src/main/Makefile
		src/main/libetpan_version.h
		src/engine/Makefile
		src/versioninfo.rc
		doc/Makefile
		tests/Makefile
		unittest/config.mk
		libetpan.pc)

# We collect all files which could potentially install public header
# files via HEADERS.  Updating any of these files will trigger
# rebuilding the header link farm.  See rules.mk for what we do with
# this information.  Because pmake does not support $(addprefix
# $(top_builddir), $(cfg_files), we need to calculate absolute path
# names here for automatic dependency tracking to work properly.
cfg_files=
crd="$(pwd)"
for cfg_file in $ac_config_files; do
  cfg_files="${cfg_files} ${crd}/${cfg_file}"
done
AC_SUBST(cfg_files)

AC_OUTPUT
