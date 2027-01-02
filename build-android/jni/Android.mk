LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)

ifeq ($(OPENSSL_PATH),)
$(error OPENSSL_PATH must be set)
endif

ifeq ($(CYRUS_SASL_PATH),)
$(error CYRUS_SASL_PATH must be set)
endif


ifeq ($(ICU_PATH),)
$(error ICU_PATH must be set)
endif

ifeq ($(JSON_C_PATH),)
$(error JSON_C_PATH must be set)
endif

ifeq ($(CURL_PATH),)
$(error CURL_PATH must be set)
endif

ifeq ($(LIBXML2_PATH),)
$(error LIBXML2_PATH must be set)
endif

ifeq ($(RNP_PATH),)
$(error RNP_PATH must be set)
endif

src_files = \
./src/data-types/base64.c \
./src/data-types/carray.c \
./src/data-types/charconv.c \
./src/data-types/chash.c \
./src/data-types/clist.c \
./src/data-types/connect.c \
./src/data-types/mail_cache_db.c \
./src/data-types/maillock.c \
./src/data-types/mailsasl.c \
./src/data-types/mailsem.c \
./src/data-types/mailstream.c \
./src/data-types/mailstream_cancel.c \
./src/data-types/mailstream_cfstream.c \
./src/data-types/mailstream_compress.c \
./src/data-types/mailstream_helper.c \
./src/data-types/mailstream_low.c \
./src/data-types/mailstream_socket.c \
./src/data-types/mailstream_tls.c \
./src/data-types/mailstream_ssl.c \
./src/data-types/mailstream_ssl_internal.c \
./src/data-types/mailstream_openssl.c \
./src/data-types/mailstream_gnutls.c \
./src/data-types/mailhttp.c \
./src/data-types/mailhttp_curl.c \
./src/data-types/mailjson.c \
./src/data-types/md5.c \
./src/data-types/mmapstring.c \
./src/data-types/timeutils.c \
./src/low-level/gmail/mailgmail.c \
./src/low-level/gmail/mailgmail_http.c \
./src/low-level/gmail/mailgmail_parser.c \
./src/low-level/gmail/mailgmail_types.c \
./src/low-level/gmail/mailgmail_url.c \
./src/low-level/imap/acl.c \
./src/low-level/imap/acl_parser.c \
./src/low-level/imap/acl_sender.c \
./src/low-level/imap/acl_types.c \
./src/low-level/imap/annotatemore.c \
./src/low-level/imap/annotatemore_parser.c \
./src/low-level/imap/annotatemore_sender.c \
./src/low-level/imap/annotatemore_types.c \
./src/low-level/imap/condstore.c \
./src/low-level/imap/condstore_types.c \
./src/low-level/imap/enable.c \
./src/low-level/imap/idle.c \
./src/low-level/imap/mailimap.c \
./src/low-level/imap/mailimap_compress.c \
./src/low-level/imap/mailimap_extension.c \
./src/low-level/imap/mailimap_helper.c \
./src/low-level/imap/mailimap_id.c \
./src/low-level/imap/mailimap_id_parser.c \
./src/low-level/imap/mailimap_id_sender.c \
./src/low-level/imap/mailimap_id_types.c \
./src/low-level/imap/mailimap_keywords.c \
./src/low-level/imap/mailimap_oauth2.c \
./src/low-level/imap/mailimap_parser.c \
./src/low-level/imap/mailimap_print.c \
./src/low-level/imap/mailimap_sender.c \
./src/low-level/imap/mailimap_socket.c \
./src/low-level/imap/mailimap_sort.c \
./src/low-level/imap/mailimap_sort_types.c \
./src/low-level/imap/mailimap_ssl.c \
./src/low-level/imap/mailimap_types.c \
./src/low-level/imap/mailimap_types_helper.c \
./src/low-level/imap/namespace.c \
./src/low-level/imap/namespace_parser.c \
./src/low-level/imap/namespace_sender.c \
./src/low-level/imap/namespace_types.c \
./src/low-level/imap/qresync.c \
./src/low-level/imap/qresync_types.c \
./src/low-level/imap/quota.c \
./src/low-level/imap/quota_parser.c \
./src/low-level/imap/quota_sender.c \
./src/low-level/imap/quota_types.c \
./src/low-level/imap/uidplus.c \
./src/low-level/imap/uidplus_parser.c \
./src/low-level/imap/uidplus_sender.c \
./src/low-level/imap/uidplus_types.c \
./src/low-level/imap/xgmlabels.c \
./src/low-level/imap/xgmmsgid.c \
./src/low-level/imap/xgmthrid.c \
./src/low-level/imap/xlist.c \
./src/low-level/imf/mailimf.c \
./src/low-level/imf/mailimf_types.c \
./src/low-level/imf/mailimf_types_helper.c \
./src/low-level/imf/mailimf_write_file.c \
./src/low-level/imf/mailimf_write_generic.c \
./src/low-level/imf/mailimf_write_mem.c \
./src/low-level/mime/mailmime.c \
./src/low-level/mime/mailmime_content.c \
./src/low-level/mime/mailmime_decode.c \
./src/low-level/mime/mailmime_disposition.c \
./src/low-level/mime/mailmime_rfc2231.c \
./src/low-level/mime/mailmime_types.c \
./src/low-level/mime/mailmime_types_helper.c \
./src/low-level/mime/mailmime_write_file.c \
./src/low-level/mime/mailmime_write_generic.c \
./src/low-level/mime/mailmime_write_mem.c \
./src/low-level/nntp/newsnntp.c \
./src/low-level/nntp/newsnntp_socket.c \
./src/low-level/nntp/newsnntp_ssl.c \
./src/low-level/pop3/mailpop3.c \
./src/low-level/pop3/mailpop3_helper.c \
./src/low-level/pop3/mailpop3_socket.c \
./src/low-level/pop3/mailpop3_ssl.c \
./src/low-level/smtp/mailsmtp.c \
./src/low-level/smtp/mailsmtp_helper.c \
./src/low-level/smtp/mailsmtp_oauth2.c \
./src/low-level/smtp/mailsmtp_socket.c \
./src/low-level/smtp/mailsmtp_ssl.c \
./src/main/libetpan_version.c \
./src/driver/implementation/data-message/data_message_driver.c \
./src/driver/interface/maildriver.c \
./src/driver/interface/maildriver_tools.c \
./src/driver/interface/maildriver_types.c \
./src/driver/interface/maildriver_types_helper.c \
./src/driver/interface/mailfolder.c \
./src/driver/interface/mailmessage.c \
./src/driver/interface/mailmessage_tools.c \
./src/driver/interface/mailmessage_types.c \
./src/driver/interface/mailstorage.c \
./src/driver/interface/mailstorage_tools.c

src_files += \
./src/low-level/jmap/mailjmap.c \
./src/low-level/jmap/mailjmap_blob.c \
./src/low-level/jmap/mailjmap_http.c \
./src/low-level/jmap/mailjmap_mail.c \
./src/low-level/jmap/mailjmap_request.c \
./src/low-level/jmap/mailjmap_response.c \
./src/low-level/jmap/mailjmap_types.c

src_files += \
./src/low-level/feed/date.c \
./src/low-level/feed/newsfeed.c \
./src/low-level/feed/newsfeed_item.c \
./src/low-level/feed/newsfeed_item_enclosure.c \
./src/low-level/feed/newsfeed_private.c \
./src/low-level/feed/parser.c \
./src/low-level/feed/parser_atom03.c \
./src/low-level/feed/parser_atom10.c \
./src/low-level/feed/parser_rdf.c \
./src/low-level/feed/parser_rss20.c \
./src/driver/implementation/feed/feeddriver.c \
./src/driver/implementation/feed/feeddriver_message.c \
./src/driver/implementation/feed/feedstorage.c

src_files += \
./src/low-level/pgp/mailpgp.c \
./src/low-level/pgp/mailpgp_rnp.c

NDK_TOOLCHAIN_VERSION := clang
LOCAL_MODULE := etpan
LOCAL_SRC_FILES := $(addprefix ../../, $(src_files))
LOCAL_CFLAGS += -DHAVE_CONFIG_H=1 -DHAVE_ICU=1 -DU_STATIC_IMPLEMENTATION=1 -DHAVE_JSON=1 -DHAVE_CURL=1 -DHAVE_FEED=1 -DUSE_PGP_RNP=1
c_includes = \
src \
src/data-types \
src/low-level \
src/low-level/feed \
src/low-level/gmail \
src/low-level/jmap \
src/low-level/imap \
src/low-level/imf \
src/low-level/mime \
src/low-level/nntp \
src/low-level/pgp \
src/low-level/pop3 \
src/low-level/smtp \
src/main \
src/driver/implementation/data-message \
src/driver/implementation/feed \
src/driver/interface

LOCAL_C_INCLUDES = $(addprefix ../../, $(c_includes)) \
  libetpan-android/include \
  $(OPENSSL_PATH)/include $(CYRUS_SASL_PATH)/include $(ICU_PATH)/include	  libetpan-android/include/libetpan \
  $(JSON_C_PATH)/include \
  $(CURL_PATH)/include \
  $(LIBXML2_PATH)/include/libxml2 \
  $(RNP_PATH)/include \
  $(OPENSSL_PATH)/include \
  $(LOCAL_PATH)/../include $(LOCAL_PATH)/../include/libetpan

include $(BUILD_STATIC_LIBRARY)
