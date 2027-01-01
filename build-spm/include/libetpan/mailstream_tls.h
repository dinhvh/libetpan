/* Additive TLS policy and diagnostics API. Legacy entry points keep their defaults. */
#ifndef MAILSTREAM_TLS_H
#define MAILSTREAM_TLS_H
#include <libetpan/mailstream_ssl.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct mailstream_tls_options mailstream_tls_options;
typedef struct mailstream_tls_result mailstream_tls_result;
typedef struct mailstream_tls_peer mailstream_tls_peer;
typedef struct mailstream_tls_exception mailstream_tls_exception;

enum mailstream_tls_status {
  MAILSTREAM_TLS_OK = 0, /* Requested connection/evaluation operation succeeded. */
  MAILSTREAM_TLS_ERROR_ARGUMENT, /* Missing identity or invalid argument. */
  MAILSTREAM_TLS_ERROR_UNSUPPORTED, /* Backend cannot implement requested policy. */
  MAILSTREAM_TLS_ERROR_MEMORY, /* Allocation failed; result may be unavailable. */
  MAILSTREAM_TLS_ERROR_CONNECTION, /* Resolution or transport connection failed. */
  MAILSTREAM_TLS_ERROR_TIMEOUT, /* An enforced network/handshake deadline expired. */
  MAILSTREAM_TLS_ERROR_HANDSHAKE, /* TLS negotiation or peer alert failure. */
  MAILSTREAM_TLS_ERROR_CONFIGURATION, /* Trust material or settings could not be applied. */
  MAILSTREAM_TLS_ERROR_CERTIFICATE, /* Completed evaluation rejected the certificate. */
  MAILSTREAM_TLS_ERROR_EVALUATION /* Evaluation failed without establishing trust. */
};

enum mailstream_tls_verdict {
  MAILSTREAM_TLS_NOT_EVALUATED, /* No evaluation, including application-managed mode. */
  MAILSTREAM_TLS_TRUSTED, /* Passed the specified identity and trust policy. */
  MAILSTREAM_TLS_REJECTED, /* Failed one or more certificate policy requirements. */
  MAILSTREAM_TLS_EVALUATION_FAILED, /* Evaluator failed; no trust decision established. */
  MAILSTREAM_TLS_ACCEPTED_BY_EXCEPTION /* Accepted solely by a scoped user/application approval. */
};

enum mailstream_tls_failure {
  MAILSTREAM_TLS_FAILURE_UNTRUSTED = 1 << 0,
  MAILSTREAM_TLS_FAILURE_IDENTITY = 1 << 1,
  MAILSTREAM_TLS_FAILURE_EXPIRED = 1 << 2,
  MAILSTREAM_TLS_FAILURE_NOT_YET_VALID = 1 << 3,
  MAILSTREAM_TLS_FAILURE_OTHER = 1 << 4 /* Never eligible for an exception. */
};

enum mailstream_tls_trust_source {
  MAILSTREAM_TLS_TRUST_DEFAULT,
  MAILSTREAM_TLS_TRUST_CUSTOM_ONLY,
  MAILSTREAM_TLS_TRUST_DEFAULT_AND_CUSTOM
};

enum mailstream_tls_verification {
  MAILSTREAM_TLS_VERIFY_STRICT,
  MAILSTREAM_TLS_VERIFY_APPLICATION_MANAGED /* Caller MUST gate authentication itself. */
};

enum mailstream_tls_default_mode {
  MAILSTREAM_TLS_DEFAULT_LEGACY, /* Initial setting: old API semantics. */
  MAILSTREAM_TLS_DEFAULT_SECURE /* Old APIs must authenticate chain and identity. */
};

/* Startup configuration only; do not toggle around individual connections. */
LIBETPAN_EXPORT
int mailstream_tls_set_default_mode(
    enum mailstream_tls_default_mode mode);

LIBETPAN_EXPORT
enum mailstream_tls_default_mode
mailstream_tls_get_default_mode(void);

/* Options are mutable builders, not safe for concurrent mutation. Setters copy data. */
LIBETPAN_EXPORT
mailstream_tls_options * mailstream_tls_options_new(void);

LIBETPAN_EXPORT
void mailstream_tls_options_free(
    mailstream_tls_options * options);

LIBETPAN_EXPORT
int mailstream_tls_options_set_peer_name(
    mailstream_tls_options *, const char * name);

LIBETPAN_EXPORT
int mailstream_tls_options_set_server_name(
    mailstream_tls_options *, const char * dns_name);

/* Endpoint is required to create/use scoped exceptions on descriptor opens. */
LIBETPAN_EXPORT
int mailstream_tls_options_set_endpoint(
    mailstream_tls_options *, const char * host, uint16_t port);

LIBETPAN_EXPORT
int mailstream_tls_options_set_verification(
    mailstream_tls_options *, enum mailstream_tls_verification);

LIBETPAN_EXPORT
int mailstream_tls_options_set_trust_source(
    mailstream_tls_options *, enum mailstream_tls_trust_source);

LIBETPAN_EXPORT
int mailstream_tls_options_add_trust_anchor_der(
    mailstream_tls_options *, const unsigned char *, size_t);

LIBETPAN_EXPORT
int mailstream_tls_options_set_client_certificate_der(
    mailstream_tls_options *, const unsigned char *, size_t);

LIBETPAN_EXPORT
int mailstream_tls_options_set_client_private_key_der(
    mailstream_tls_options *, const unsigned char *, size_t);

/* On failure *stream is NULL. Available diagnostics are independently owned.
 * NULL options means strict defaults. Host connects derive missing identity/SNI
 * from server; descriptor opens require options with identity. Timeout is seconds;
 * 0 uses the configured network default, not infinity. Native evaluation/DNS may
 * not be interruptible by that network timeout. Explicit application-managed mode
 * returns an unverified stream with NOT_EVALUATED, never TRUSTED.
 * Descriptor opens consume fd on success only; caller closes it on failure. */
LIBETPAN_EXPORT
int mailstream_ssl_connect_with_options(const char *, uint16_t,
    time_t, const mailstream_tls_options *, mailstream ** stream,
    mailstream_tls_result ** result);

LIBETPAN_EXPORT
int mailstream_ssl_open_with_options(int fd, time_t,
    const mailstream_tls_options *, mailstream ** stream,
    mailstream_tls_result ** result);

/* Called only after successful protocol STARTTLS negotiation. On any failure
 * closes the connection and sets *stream to NULL; never resumes plaintext. */
LIBETPAN_EXPORT
int mailstream_tls_upgrade_with_options(mailstream ** stream,
    time_t, const mailstream_tls_options *, mailstream_tls_result ** result);

LIBETPAN_EXPORT
void mailstream_tls_result_free(mailstream_tls_result *);

LIBETPAN_EXPORT
enum mailstream_tls_verdict mailstream_tls_result_get_verdict(
    const mailstream_tls_result *);

LIBETPAN_EXPORT
int mailstream_tls_result_get_status(
    const mailstream_tls_result *);

LIBETPAN_EXPORT
unsigned int mailstream_tls_result_get_failures(
    const mailstream_tls_result *);

LIBETPAN_EXPORT
long mailstream_tls_result_get_native_error(
    const mailstream_tls_result *);

LIBETPAN_EXPORT
int mailstream_tls_result_get_backend(
    const mailstream_tls_result *, enum mailstream_ssl_backend *);

/* Borrowed descriptions/identity valid for result's lifetime. */
LIBETPAN_EXPORT
const char * mailstream_tls_result_get_error_description(
    const mailstream_tls_result *);

LIBETPAN_EXPORT
const char * mailstream_tls_result_get_peer_name(
    const mailstream_tls_result *);

/* Each element is an owned MMAPString*: str contains binary DER X.509 bytes,
 * len is the byte count. Leaf first; completeness/root presence is not promised.
 * CFNetwork may provide a built chain including local certificates. Success with
 * no evidence returns an empty array. Failure sets *chain=NULL. Independent of
 * result; free array AND elements with mailstream_certificate_chain_free(),
 * never carray_free() alone. Certificate presence does not imply trust. */
LIBETPAN_EXPORT
int mailstream_tls_result_copy_certificate_chain(
    const mailstream_tls_result *, carray ** chain);

/* Capture/evaluate without authorizing a connection; caller gates application I/O. */
LIBETPAN_EXPORT
int mailstream_tls_copy_peer(
    mailstream *, mailstream_tls_peer **);

LIBETPAN_EXPORT
void mailstream_tls_peer_free(mailstream_tls_peer *);

LIBETPAN_EXPORT
int mailstream_tls_evaluate(const mailstream_tls_peer *,
    const mailstream_tls_options *, mailstream_tls_result **);

/* Explicit approval of a rejected result. In-memory, same endpoint/identity/leaf/
 * policy/backend, one attempt shared across all option references. No global trust
 * change. Only classified supported failures can be approved. */
LIBETPAN_EXPORT
int mailstream_tls_exception_create(
    const mailstream_tls_result *, unsigned int approved_failures,
    mailstream_tls_exception **);

LIBETPAN_EXPORT
void mailstream_tls_exception_free(mailstream_tls_exception *);

LIBETPAN_EXPORT
int mailstream_tls_options_set_exception(
    mailstream_tls_options *, mailstream_tls_exception *);

#ifdef __cplusplus
}
#endif
#endif
