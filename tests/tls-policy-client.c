/* Local integration fixture client; see tls-policy-test.py. */
#include <libetpan/libetpan.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char ** argv)
{
  mailstream_tls_options * o;
  mailstream_tls_result * r = NULL;
  mailstream * s = NULL;
  carray * chain = NULL;
  enum mailstream_ssl_backend backend;
  unsigned char der[32768];
  size_t n;
  FILE * f;
  int status, expected;
  if (argc != 8) {
    return 2;
  }
  backend = (enum mailstream_ssl_backend) atoi(argv[1]);
  if (!mailstream_ssl_backend_is_available(backend)) {
    return 77;
  }
  assert(!mailstream_ssl_set_backend(backend));
  o = mailstream_tls_options_new();
  assert(o);
  assert(!mailstream_tls_options_set_peer_name(o, argv[4]));
  assert(!mailstream_tls_options_set_server_name(o, "localhost"));
  if (strcmp(argv[5], "-") != 0) {
    f = fopen(argv[5], "rb");
    assert(f);
    n = fread(der, 1, sizeof(der), f);
    fclose(f);
    assert(n && n < sizeof(der));
    assert(!mailstream_tls_options_add_trust_anchor_der(o, der, n));
    assert(!mailstream_tls_options_set_trust_source(
        o, MAILSTREAM_TLS_TRUST_CUSTOM_ONLY));
  }
  if (atoi(argv[6]) == 1) {
    assert(!mailstream_tls_options_set_verification(
        o, MAILSTREAM_TLS_VERIFY_APPLICATION_MANAGED));
  }
  expected = atoi(argv[7]);
  if (atoi(argv[6]) == 2 || atoi(argv[6]) == 3) {
    enum mailstream_ssl_connect_error error;
    assert(!mailstream_tls_set_default_mode(
        atoi(argv[6]) == 3 ? MAILSTREAM_TLS_DEFAULT_SECURE
                           : MAILSTREAM_TLS_DEFAULT_LEGACY));
    s = mailstream_ssl_connect_timeout(
        argv[2], (uint16_t) atoi(argv[3]), 5, NULL, NULL, &error);
    assert((s != NULL) == (expected == 0));
    if (s) {
      mailstream_close(s);
    }
    mailstream_tls_options_free(o);
    return 0;
  }
  status = mailstream_ssl_connect_with_options(
      argv[2], (uint16_t) atoi(argv[3]), 5, o, &s, &r);
  if (status != expected) {
    fprintf(stderr, "expected %d got %d (%s), native %ld\n", expected, status,
        mailstream_tls_result_get_error_description(r),
        mailstream_tls_result_get_native_error(r));
    return 1;
  }
  assert(r);
  if (status == 0) {
    assert(s);
    mailstream_close(s);
  } else {
    assert(!s);
  }
  assert(!mailstream_tls_result_copy_certificate_chain(r, &chain));
  assert(chain && carray_count(chain) > 0);
  if (expected == MAILSTREAM_TLS_ERROR_CERTIFICATE) {
    assert(mailstream_tls_result_get_verdict(r) == MAILSTREAM_TLS_REJECTED);
  }
  if (atoi(argv[6]) == 1) {
    assert(
        mailstream_tls_result_get_verdict(r) == MAILSTREAM_TLS_NOT_EVALUATED);
  }
#ifdef __APPLE__
  if (backend == MAILSTREAM_SSL_BACKEND_CFNETWORK && !atoi(argv[6])) {
    SecTrustRef trust = NULL;
    assert(!mailstream_tls_result_copy_sec_trust(r, &trust));
    mailstream_tls_result_free(r);
    r = NULL;
    assert(trust);
    CFRelease(trust);
  }
#endif
  if (atoi(argv[6]) == 4) {
    mailstream_tls_exception * exception = NULL;
    assert(!mailstream_tls_exception_create(
        r, mailstream_tls_result_get_failures(r), &exception));
    assert(!mailstream_tls_options_set_exception(o, exception));
    mailstream_tls_exception_free(exception);
    mailstream_tls_result_free(r);
    r = NULL;
    status = mailstream_ssl_connect_with_options(
        argv[2], (uint16_t) atoi(argv[3]), 5, o, &s, &r);
    if (status) {
      fprintf(stderr, "exception retry failed: %d native %ld\n", status,
          mailstream_tls_result_get_native_error(r));
    }
    assert(!status && s &&
           mailstream_tls_result_get_verdict(r) ==
               MAILSTREAM_TLS_ACCEPTED_BY_EXCEPTION);
    mailstream_close(s);
    mailstream_tls_result_free(r);
    r = NULL;
    assert(
        mailstream_ssl_connect_with_options(argv[2], (uint16_t) atoi(argv[3]),
            5, o, &s, &r) == MAILSTREAM_TLS_ERROR_ARGUMENT);
    assert(!s);
  }
  mailstream_tls_result_free(r);
  /* Chain copies survive result and connection cleanup. */
  assert(((MMAPString *) carray_get(chain, 0))->len > 0);
  mailstream_certificate_chain_free(chain);
  mailstream_tls_options_free(o);
  return 0;
}
