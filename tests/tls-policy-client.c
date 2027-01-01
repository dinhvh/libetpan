/* Local integration fixture client; see tls-policy-test.py. */
#include <libetpan/libetpan.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void check_protocol(int mode, const char * host, uint16_t port,
    mailstream_tls_options * options, int expected)
{
  mailstream_tls_result * r = NULL;
  int status;
  if (mode >= 30) {
    assert(!mailstream_tls_set_default_mode(MAILSTREAM_TLS_DEFAULT_SECURE));
  }
  switch (mode % 10) {
  case 0: {
    mailimap * session = mailimap_new(0, NULL);
    assert(session);
    session->imap_timeout = 3;
    if (mode >= 20) {
      status = mailimap_socket_connect(session, host, port);
      assert(session->imap_stream);
      if (mode >= 30) {
        status = mailimap_socket_starttls(session);
      } else {
        status = mailimap_socket_starttls_with_options(session, options, &r);
      }
    } else {
      status =
          mailimap_ssl_connect_with_options(session, host, port, options, &r);
    }
    if (expected) {
      assert(status != MAILIMAP_NO_ERROR);
      assert(!session->imap_stream);
    } else {
      assert(session->imap_stream);
    }
    if (session->imap_stream) {
      mailstream_close(session->imap_stream);
      session->imap_stream = NULL;
    }
    mailimap_free(session);
    break;
  }
  case 1: {
    mailpop3 * session = mailpop3_new(0, NULL);
    assert(session);
    session->pop3_timeout = 3;
    if (mode >= 20) {
      status = mailpop3_socket_connect(session, host, port);
      assert(session->pop3_stream);
      if (mode >= 30) {
        status = mailpop3_socket_starttls(session);
      } else {
        status = mailpop3_socket_starttls_with_options(session, options, &r);
      }
    } else {
      status =
          mailpop3_ssl_connect_with_options(session, host, port, options, &r);
    }
    if (expected) {
      assert(status != MAILPOP3_NO_ERROR);
      assert(!session->pop3_stream);
    } else {
      assert(session->pop3_stream);
    }
    if (session->pop3_stream) {
      mailstream_close(session->pop3_stream);
      session->pop3_stream = NULL;
    }
    mailpop3_free(session);
    break;
  }
  case 2: {
    mailsmtp * session = mailsmtp_new(0, NULL);
    assert(session);
    session->smtp_timeout = 3;
    if (mode >= 20) {
      status = mailsmtp_socket_connect(session, host, port);
      assert(session->stream);
      assert(mailesmtp_ehlo(session) == MAILSMTP_NO_ERROR);
      if (mode >= 30) {
        status = mailsmtp_socket_starttls(session);
      } else {
        status = mailsmtp_socket_starttls_with_options(session, options, &r);
      }
    } else {
      status =
          mailsmtp_ssl_connect_with_options(session, host, port, options, &r);
    }
    if (expected) {
      assert(status != MAILSMTP_NO_ERROR);
      assert(!session->stream);
    } else {
      assert(session->stream);
    }
    if (session->stream) {
      mailstream_close(session->stream);
      session->stream = NULL;
    }
    mailsmtp_free(session);
    break;
  }
  case 3: {
    newsnntp * session = newsnntp_new(0, NULL);
    assert(session);
    session->nntp_timeout = 3;
    status =
        newsnntp_ssl_connect_with_options(session, host, port, options, &r);
    if (expected) {
      assert(status != NEWSNNTP_NO_ERROR);
      assert(!session->nntp_stream);
    } else {
      assert(session->nntp_stream);
    }
    if (session->nntp_stream) {
      mailstream_close(session->nntp_stream);
      session->nntp_stream = NULL;
    }
    newsnntp_free(session);
    break;
  }
  default:
    abort();
  }
  if (mode < 30) {
    if (!r || mailstream_tls_result_get_status(r) != expected) {
      fprintf(stderr, "mode %d protocol %d TLS %d expected %d\n", mode, status,
          mailstream_tls_result_get_status(r), expected);
    }
    assert(r && mailstream_tls_result_get_status(r) == expected);
  }
  mailstream_tls_result_free(r);
}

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
  if (strcmp(argv[4], "-")) {
    assert(!mailstream_tls_options_set_peer_name(o, argv[4]));
  }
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
  if (atoi(argv[6]) == -1) {
    assert(!mailstream_tls_options_set_trust_source(
        o, MAILSTREAM_TLS_TRUST_DEFAULT_AND_CUSTOM));
  }
  if (atoi(argv[6]) == -2) {
    assert(!mailstream_tls_options_set_trust_source(
        o, MAILSTREAM_TLS_TRUST_CUSTOM_ONLY));
  }
  if (atoi(argv[6]) == 1) {
    assert(!mailstream_tls_options_set_verification(
        o, MAILSTREAM_TLS_VERIFY_APPLICATION_MANAGED));
  }
  expected = atoi(argv[7]);
  if (backend == MAILSTREAM_SSL_BACKEND_CFNETWORK && atoi(argv[6]) < 30 &&
      atoi(argv[6]) != 1 && atoi(argv[6]) != 2 && atoi(argv[6]) != 3 &&
      atoi(argv[6]) != 7 && atoi(argv[6]) != 8 &&
      (strcmp(argv[5], "-") || atoi(argv[6]) == -2 ||
          strcmp(argv[4], "localhost"))) {
    expected = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
  }
  if (atoi(argv[6]) >= 10) {
    check_protocol(
        atoi(argv[6]), argv[2], (uint16_t) atoi(argv[3]), o, expected);
    mailstream_tls_options_free(o);
    return 0;
  }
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
  status =
      mailstream_ssl_connect_with_options(argv[2], (uint16_t) atoi(argv[3]),
          atoi(argv[6]) == 8 ? 1 : 5, atoi(argv[6]) == 7 ? NULL : o, &s, &r);
  if (status != expected) {
    fprintf(stderr, "expected %d got %d (%s), native %ld\n", expected, status,
        mailstream_tls_result_get_error_description(r),
        mailstream_tls_result_get_native_error(r));
    return 1;
  }
  assert(r);
  if (status == 0) {
    assert(s);
    if (atoi(argv[6]) == 1 && strcmp(argv[5], "-")) {
      mailstream_tls_peer * peer = NULL;
      mailstream_tls_result * evaluation = NULL;
      assert(!mailstream_tls_copy_peer(s, &peer));
      assert(!mailstream_tls_options_set_verification(
          o, MAILSTREAM_TLS_VERIFY_STRICT));
      assert(!mailstream_tls_evaluate(peer, o, &evaluation));
      assert(mailstream_tls_result_get_verdict(evaluation) ==
             MAILSTREAM_TLS_TRUSTED);
      mailstream_tls_result_free(evaluation);
      mailstream_tls_peer_free(peer);
    }
    mailstream_close(s);
  } else {
    assert(!s);
  }
  assert(!mailstream_tls_result_copy_certificate_chain(r, &chain));
  assert(chain);
  if (expected == MAILSTREAM_TLS_ERROR_TIMEOUT ||
      expected == MAILSTREAM_TLS_ERROR_UNSUPPORTED) {
    mailstream_certificate_chain_free(chain);
    mailstream_tls_result_free(r);
    mailstream_tls_options_free(o);
    return 0;
  }
  assert(carray_count(chain) > 0);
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
  if (atoi(argv[6]) == 4 || atoi(argv[6]) == 5) {
    mailstream_tls_exception * exception = NULL;
    assert(!mailstream_tls_exception_create(
        r, mailstream_tls_result_get_failures(r), &exception));
    assert(!mailstream_tls_options_set_exception(o, exception));
    mailstream_tls_exception_free(exception);
    mailstream_tls_result_free(r);
    r = NULL;
    status =
        mailstream_ssl_connect_with_options(argv[2], (uint16_t) atoi(argv[3]),
            atoi(argv[6]) == 8 ? 1 : 5, atoi(argv[6]) == 7 ? NULL : o, &s, &r);
    if (status && atoi(argv[6]) == 4) {
      fprintf(stderr, "exception retry failed: %d native %ld\n", status,
          mailstream_tls_result_get_native_error(r));
    }
    if (atoi(argv[6]) == 4) {
      assert(!status && s &&
             mailstream_tls_result_get_verdict(r) ==
                 MAILSTREAM_TLS_ACCEPTED_BY_EXCEPTION);
      mailstream_close(s);
    } else {
      assert(status == MAILSTREAM_TLS_ERROR_CERTIFICATE && !s);
    }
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
