# libEtPan! -- a mail stuff library
#
# Copyright (C) 2007 g10 Code GmbH
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
# 3. Neither the name of the libEtPan! project nor the names of its
#    contributors may be used to endorse or promote products derived
#    from this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.

include $(top_srcdir)/rules.mk

ACLOCAL_AMFLAGS = -I m4

EXTRA_DIST = libetpan.pc.in libetpan-config.h.in COPYRIGHT \
	tools/public_headers.py README.md \
	unittest/public-headers/test_public_headers.py \
	unittest/mailpgp/fixtures/hidden-recipient-secret.asc \
	unittest/mailpgp/fixtures/hidden-recipient-message.eml \
	unittest/mailpgp/fixtures/hidden-recipient-body.txt \
	unittest/jmap/data/blob/download-message.eml \
	unittest/jmap/data/blob/upload-response.json \
	unittest/jmap/data/email/get-multipart-vendor.json \
	unittest/jmap/data/mailbox/changes.json \
	unittest/jmap/data/mailbox/get.json \
	unittest/jmap/data/mailbox/query.json \
	unittest/jmap/data/mailbox/set.json \
	unittest/jmap/data/request/mailbox-get.json \
	unittest/jmap/data/request/email-query-get-result-reference.json \
	unittest/jmap/data/response/method-success-and-error.json \
	unittest/jmap/data/response/problem-limit.json \
	unittest/jmap/data/session/fastmail-style.json \
	unittest/jmap/data/session/minimal.json

# The file stamp-prepare is generated in the top build directory by
# rules defined in rules.mk.
CLEANFILES = stamp-prepare libetpan-config.h 

DISTCLEANFILES = libetpan.pc

SUBDIRS = build-windows include src tests doc

BUILT_SOURCES += libetpan-config.h

etpaninclude_HEADERS = libetpan-config.h

pkgconfigdir = $(libdir)/pkgconfig
pkgconfig_DATA = libetpan.pc

# We need to build the header file before the link farm for VPATH
# builds.
$(top_builddir)/stamp-prepare: libetpan-config.h

libetpan-config.h: libetpan-config.h.in config.h
	cat $(srcdir)/libetpan-config.h.in | $(CPP) -I$(top_builddir) - \
	| sed -e '/^#/d;/^[ \t]*$$/d;s/^@/#/' > $@

.PHONY: public-headers-check unittest
public-headers-check: stamp-prepare
	$(PYTHON) $(top_srcdir)/tools/public_headers.py \
		--source-root $(top_srcdir) --build-root $(top_builddir) \
		check --include-dir $(top_builddir)/include/libetpan

unittest:
	$(MAKE) -C unittest check

check-local: unittest

EXTRA_DIST += unittest/Makefile unittest/config.mk.in unittest/charconv/main.c \
	unittest/xctest/CharconvTests.m \
	unittest/charconv/charset_cases.h unittest/charconv/charset_cases_test.c \
	unittest/charconv/charset_singlebyte_cases.c \
	unittest/charconv/charset_multibyte_cases.c \
	unittest/charconv/charset_case_vectors.h \
	unittest/charconv/charset_apple_cases.h \
	unittest/charconv/data/iconv-glibc-charsets.txt \
	unittest/charconv/data/provider-comparison.json \
	unittest/charconv/data/apple-provider-comparison.json

EXTRA_DIST += unittest/plaintext-rendering/data/input/icu-optional-iso-8859-16.eml \
	unittest/plaintext-rendering/data/output/icu-optional-iso-8859-16.txt \
	unittest/plaintext-rendering/data/input/icu-optional-viscii.eml \
	unittest/plaintext-rendering/data/output/icu-optional-viscii.txt \
	unittest/plaintext-rendering/data/input/icu-optional-koi8-t.eml \
	unittest/plaintext-rendering/data/output/icu-optional-koi8-t.txt

EXTRA_DIST += unittest/mailstream-ssl/test_windows_write_wait.py \
	unittest/mailstream-ssl/windows_write_wait_mocks.c

EXTRA_DIST += unittest/mailstream-ssl/policy_test.c \
	unittest/mailstream-ssl/test_cfstream_identity.py
