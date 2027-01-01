#include <assert.h>
#include <string.h>
#include "mailstream_tls_internal.h"
#include "mailstream.h"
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
  exception_test();
  mailstream_tls_options_free(NULL);
  mailstream_tls_result_free(NULL);
  return 0;
}
