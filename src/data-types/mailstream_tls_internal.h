#ifndef MAILSTREAM_TLS_INTERNAL_H
#define MAILSTREAM_TLS_INTERNAL_H
#include "mailstream_tls.h"
#include "mmapstring.h"
#include "mailstream_ssl_internal.h"

struct mailstream_tls_options {
  char *peer_name, *server_name, *endpoint, *ca_file, *ca_path;
  uint16_t port;
  int server_name_set;
  enum mailstream_tls_verification verification;
  enum mailstream_tls_trust_source trust_source;
  carray * anchors;
  MMAPString *client_cert, *client_key;
  mailstream_tls_exception * exception;
};

struct mailstream_tls_result {
  int status, backend_set, complete;
  enum mailstream_ssl_backend backend;
  enum mailstream_tls_verdict verdict;
  unsigned int failures;
  long native_error;
  carray * chain;
  mailstream_tls_options * policy;
};

struct mailstream_tls_peer {
  enum mailstream_ssl_backend backend;
  carray * chain;
};

/* Embedded only in private backend contexts; never changes public layouts. */
struct mailstream_tls_context {
  int active, error;
  char *name, *ca_file, *ca_path;
  const mailstream_tls_options * options;
  mailstream_tls_options * owned_options;
  mailstream_tls_result * result;
};

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_string(char **, const char *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_chain_copy(
    const carray *, carray **);

MAILSTREAM_SSL_INTERNAL
mailstream_tls_options * mailstream_tls_options_copy(
    const mailstream_tls_options *);

MAILSTREAM_SSL_INTERNAL
mailstream_tls_result * mailstream_tls_result_new(void);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_result_status(
    mailstream_tls_result *, int);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_check(carray *,
    const mailstream_tls_options *, mailstream_tls_result *,
    enum mailstream_ssl_backend);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_verify_openssl(
    const carray *, const mailstream_tls_options *, mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_verify_gnutls(
    const carray *, const mailstream_tls_options *, mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_verify_apple(
    const carray *, const mailstream_tls_options *, mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
void mailstream_tls_context_init(
    struct mailstream_tls_context *);

MAILSTREAM_SSL_INTERNAL
void mailstream_tls_context_clear(
    struct mailstream_tls_context *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_context_prepare(
    struct mailstream_tls_context *, enum mailstream_ssl_backend);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_context_check(
    struct mailstream_tls_context *, carray *, enum mailstream_ssl_backend);

MAILSTREAM_SSL_INTERNAL
void mailstream_tls_context_fail(
    struct mailstream_tls_context *, int);

MAILSTREAM_SSL_INTERNAL
void mailstream_ssl_set_tls_options(
    struct mailstream_ssl_context *, const mailstream_tls_options *,
    mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
void mailstream_openssl_set_tls_options(
    struct mailstream_ssl_context *, const mailstream_tls_options *,
    mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
void mailstream_gnutls_set_tls_options(
    struct mailstream_ssl_context *, const mailstream_tls_options *,
    mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
int mailstream_cfstream_set_tls_options(
    mailstream *, const mailstream_tls_options *, mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
enum mailstream_ssl_backend
mailstream_tls_stream_backend(mailstream *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_exception_begin(
    mailstream_tls_exception *);

MAILSTREAM_SSL_INTERNAL
int mailstream_tls_exception_apply(
    const mailstream_tls_options *, mailstream_tls_result *);

MAILSTREAM_SSL_INTERNAL
const char * mailstream_cfstream_peer_name(
    mailstream *, uint16_t *);

/* Socket-owned reference identity for STARTTLS; borrowed until stream cleanup. */
MAILSTREAM_SSL_INTERNAL
const char * mailstream_socket_peer_name(
    mailstream *, uint16_t *);
#endif
