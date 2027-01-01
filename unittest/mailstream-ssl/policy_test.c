#ifdef HAVE_CONFIG_H
#include <config.h>
#endif
#include <assert.h>
#include <string.h>
#include "mailstream_tls_internal.h"
#include "mailstream.h"
#include "mailstream_low.h"
#include <stdlib.h>
#if HAVE_PTHREAD_H
#include <pthread.h>
struct attempt {
  mailstream_tls_exception * exception;
  int status;
};

static void * consume_exception(void * data)
{
  struct attempt * attempt = data;
  attempt->status = mailstream_tls_exception_begin(attempt->exception);
  return NULL;
}
#endif
static int closed_streams;
static int mock_close(mailstream_low * low)
{
  (void) low;
  closed_streams++;
  return 0;
}

static void mock_free(mailstream_low * low)
{
  free(low);
}

static void buffered_upgrade_test(void)
{
  mailstream_low_driver driver = {0};
  mailstream_tls_options * options = mailstream_tls_options_new();
  int i;
  driver.mailstream_close = mock_close;
  driver.mailstream_free = mock_free;
  assert(options &&
         !mailstream_tls_options_set_peer_name(options, "mail.example"));
  for (i = 0; i < 2; i++) {
    mailstream_tls_result * result = NULL;
    mailstream_low * low = mailstream_low_new(NULL, &driver);
    mailstream * stream = mailstream_new(low, 128);
    int expected =
        mailstream_ssl_backend_is_available(mailstream_ssl_get_backend())
            ? MAILSTREAM_TLS_ERROR_ARGUMENT
            : MAILSTREAM_TLS_ERROR_UNSUPPORTED;
    assert(stream);
    if (i) {
      stream->write_buffer_len = 1;
    } else {
      stream->read_buffer_len = 1;
    }
    assert(mailstream_tls_upgrade_with_options(&stream, 1, options, &result) ==
           expected);
    assert(!stream && closed_streams == i + 1);
    mailstream_tls_result_free(result);
  }
  mailstream_tls_options_free(options);
}

/* Synthetic evaluation evidence tests authorization ownership and binding only;
 * native certificate validation is exercised by tests/tls-policy-test.py. */
static void exception_test(void)
{
  mailstream_tls_options *o = mailstream_tls_options_new(), *copy;
  mailstream_tls_result * r = mailstream_tls_result_new();
  mailstream_tls_exception * e = NULL;
  MMAPString * leaf = mmap_string_new("fixture certificate");
  assert(o && r && leaf);
  assert(!mailstream_tls_options_set_peer_name(o, "mail.example"));
  assert(!mailstream_tls_options_set_endpoint(o, "mail.example", 993));
  r->policy = mailstream_tls_options_copy(o);
  r->chain = carray_new(1);
  assert(r->chain);
  assert(!carray_add(r->chain, leaf, NULL));
  r->backend_set = 1;
  r->backend = MAILSTREAM_SSL_BACKEND_OPENSSL;
  r->status = MAILSTREAM_TLS_ERROR_CERTIFICATE;
  r->verdict = MAILSTREAM_TLS_REJECTED;
  r->failures = MAILSTREAM_TLS_FAILURE_IDENTITY;
  assert(mailstream_tls_exception_create(r, r->failures, &e) ==
         MAILSTREAM_TLS_ERROR_UNSUPPORTED);
  r->complete = 1;
  assert(!mailstream_tls_exception_create(r, r->failures, &e));
  assert(!mailstream_tls_options_set_exception(o, e));
  mailstream_tls_exception_free(e);
  copy = mailstream_tls_options_copy(o);
  assert(copy);
  assert(!mailstream_tls_exception_begin(copy->exception));
  assert(mailstream_tls_exception_begin(o->exception) ==
         MAILSTREAM_TLS_ERROR_ARGUMENT);
  assert(!mailstream_tls_exception_apply(copy, r));
  assert(r->verdict == MAILSTREAM_TLS_ACCEPTED_BY_EXCEPTION);
  r->failures |= MAILSTREAM_TLS_FAILURE_EXPIRED;
  assert(mailstream_tls_exception_apply(copy, r) ==
         MAILSTREAM_TLS_ERROR_CERTIFICATE);
  r->failures = MAILSTREAM_TLS_FAILURE_IDENTITY;
  assert(!mailstream_tls_options_set_endpoint(copy, "mail.example", 143));
  assert(mailstream_tls_exception_apply(copy, r) ==
         MAILSTREAM_TLS_ERROR_CERTIFICATE);
  assert(!mailstream_tls_options_set_endpoint(copy, "mail.example", 993));
  assert(!mailstream_tls_options_set_peer_name(copy, "other.example"));
  assert(mailstream_tls_exception_apply(copy, r) ==
         MAILSTREAM_TLS_ERROR_CERTIFICATE);
  assert(!mailstream_tls_options_set_peer_name(copy, "mail.example"));
  leaf->str[0] = 'X';
  assert(mailstream_tls_exception_apply(copy, r) ==
         MAILSTREAM_TLS_ERROR_CERTIFICATE);
  mailstream_tls_options_free(copy);
  mailstream_tls_options_free(o);
#if HAVE_PTHREAD_H
  {
    pthread_t threads[8];
    struct attempt attempts[8];
    unsigned int i, accepted = 0;
    r->verdict = MAILSTREAM_TLS_REJECTED;
    assert(!mailstream_tls_exception_create(r, r->failures, &e));
    for (i = 0; i < 8; i++) {
      attempts[i].exception = e;
      assert(
          !pthread_create(&threads[i], NULL, consume_exception, &attempts[i]));
    }
    for (i = 0; i < 8; i++) {
      assert(!pthread_join(threads[i], NULL));
      if (!attempts[i].status) {
        accepted++;
      } else {
        assert(attempts[i].status == MAILSTREAM_TLS_ERROR_ARGUMENT);
      }
    }
    assert(accepted == 1);
    mailstream_tls_exception_free(e);
  }
#endif
  mailstream_tls_result_free(r);
}

int main(void)
{
  mailstream_tls_options *o = mailstream_tls_options_new(), *copy;
  mailstream_tls_result * r = mailstream_tls_result_new();
  carray * chain = NULL;
  const unsigned char bytes[] = {1, 0, 2, 3};
  assert(o && r);
  assert(o->verification == MAILSTREAM_TLS_VERIFY_STRICT);
  assert(mailstream_tls_options_set_peer_name(o, "") ==
         MAILSTREAM_TLS_ERROR_ARGUMENT);
  assert(mailstream_tls_options_set_peer_name(o, "MAIL.Example") == 0);
  assert(strcmp(o->peer_name, "mail.example") == 0);
  assert(mailstream_tls_options_set_endpoint(o, "mail.example", 0) ==
         MAILSTREAM_TLS_ERROR_ARGUMENT);
  assert(mailstream_tls_options_set_endpoint(o, "mail.example", 993) == 0);
  assert(mailstream_tls_options_set_trust_source(o, 99) ==
         MAILSTREAM_TLS_ERROR_ARGUMENT);
  assert(mailstream_tls_options_add_trust_anchor_der(o, bytes, sizeof(bytes)) ==
         0);
  copy = mailstream_tls_options_copy(o);
  assert(copy);
  assert(mailstream_tls_options_set_peer_name(o, "changed.example") == 0);
  mailstream_tls_options_free(o);
  assert(strcmp(copy->peer_name, "mail.example") == 0);
  assert(((MMAPString *) carray_get(copy->anchors, 0))->len == sizeof(bytes));
  assert(memcmp(((MMAPString *) carray_get(copy->anchors, 0))->str, bytes,
             sizeof(bytes)) == 0);
  assert(mailstream_tls_check(NULL, copy, r, 99) ==
         MAILSTREAM_TLS_ERROR_UNSUPPORTED);
  assert(
      mailstream_tls_result_get_verdict(r) == MAILSTREAM_TLS_EVALUATION_FAILED);
  assert(mailstream_tls_result_copy_certificate_chain(r, &chain) == 0);
  assert(chain && carray_count(chain) == 0);
  mailstream_certificate_chain_free(chain);
  assert(mailstream_tls_options_set_peer_name(copy, "later.example") == 0);
  assert(strcmp(mailstream_tls_result_get_peer_name(r), "mail.example") == 0);
  mailstream_tls_options_free(copy);
  mailstream_tls_result_free(r);
  {
    mailstream * stream = (mailstream *) 1;
    mailstream_tls_result * result = (mailstream_tls_result *) 1;
    assert(mailstream_ssl_connect_with_options(NULL, 993, 1, NULL, &stream,
               &result) == MAILSTREAM_TLS_ERROR_ARGUMENT);
    assert(!stream && !result);
    assert(mailstream_ssl_open_with_options(0, 1, NULL, &stream, &result) ==
           MAILSTREAM_TLS_ERROR_ARGUMENT);
    assert(!stream && result &&
           mailstream_tls_result_get_verdict(result) ==
               MAILSTREAM_TLS_NOT_EVALUATED);
    mailstream_tls_result_free(result);
  }
  if (!mailstream_ssl_backend_is_available(mailstream_ssl_get_backend())) {
    mailstream * stream = NULL;
    mailstream_tls_result * result = NULL;
    assert(mailstream_ssl_connect_with_options("must-not-resolve.invalid", 993,
               1, NULL, &stream, &result) == MAILSTREAM_TLS_ERROR_UNSUPPORTED);
    assert(!stream);
    mailstream_tls_result_free(result);
  }
  buffered_upgrade_test();
  exception_test();
  mailstream_tls_options_free(NULL);
  mailstream_tls_result_free(NULL);
  return 0;
}
