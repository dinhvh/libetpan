#ifdef HAVE_CONFIG_H
#include <config.h>
#endif
#include "mailstream_tls_internal.h"
#include "mailstream.h"
#include "mailstream_low.h"
#include "mailstream_cfstream.h"
#include "mailstream_openssl.h"
#include "mailstream_gnutls.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Startup-only setting, like backend selection. */
static enum mailstream_tls_default_mode default_mode =
    MAILSTREAM_TLS_DEFAULT_LEGACY;

int mailstream_tls_set_default_mode(enum mailstream_tls_default_mode mode)
{
  if (mode != MAILSTREAM_TLS_DEFAULT_LEGACY &&
      mode != MAILSTREAM_TLS_DEFAULT_SECURE) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  default_mode = mode;
  return MAILSTREAM_TLS_OK;
}

enum mailstream_tls_default_mode mailstream_tls_get_default_mode(void)
{
  return default_mode;
}

int mailstream_tls_string(char ** target, const char * value)
{
  char * copy = value ? strdup(value) : NULL;
  if (value && !copy) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  free(*target);
  *target = copy;
  return MAILSTREAM_TLS_OK;
}

static int set_name(char ** target, const char * name)
{
  int r;
  unsigned char * p;
  if (!name || !*name) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  r = mailstream_tls_string(target, name);
  if (r) {
    return r;
  }
  for (p = (unsigned char *) *target; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') {
      *p += 'a' - 'A';
    }
  }
  return 0;
}

static int add_der(carray * a, const unsigned char * der, size_t len)
{
  MMAPString * s;
  if (!der || !len || len > 0x7fffffff) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  s = mmap_string_new_len((const char *) der, len);
  if (!s) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  if (carray_add(a, s, NULL) < 0) {
    mmap_string_free(s);
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  return 0;
}

int mailstream_tls_chain_copy(const carray * src, carray ** out)
{
  unsigned int i;
  int r;
  *out = carray_new(4);
  if (!*out) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  for (i = 0; src && i < carray_count((carray *) src); i++) {
    MMAPString * s = carray_get((carray *) src, i);
    r = add_der(*out, (unsigned char *) s->str, s->len);
    if (r) {
      mailstream_certificate_chain_free(*out);
      *out = NULL;
      return r;
    }
  }
  return 0;
}

mailstream_tls_options * mailstream_tls_options_new(void)
{
  mailstream_tls_options * o = calloc(1, sizeof(*o));
  if (!o) {
    return NULL;
  }
  o->anchors = carray_new(4);
  if (!o->anchors) {
    free(o);
    return NULL;
  }
  return o;
}

void mailstream_tls_options_free(mailstream_tls_options * o)
{
  if (!o) {
    return;
  }
  free(o->peer_name);
  free(o->server_name);
  free(o->endpoint);
  free(o->ca_file);
  free(o->ca_path);
  mailstream_certificate_chain_free(o->anchors);
  if (o->client_cert) {
    mmap_string_free(o->client_cert);
  }
  if (o->client_key) {
    volatile char * p = o->client_key->str;
    size_t n = o->client_key->len;
    while (n--) {
      *p++ = 0;
    }
    mmap_string_free(o->client_key);
  }
  mailstream_tls_exception_free(o->exception);
  free(o);
}

int mailstream_tls_options_set_peer_name(
    mailstream_tls_options * o, const char * s)
{
  return o ? set_name(&o->peer_name, s) : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

int mailstream_tls_options_set_server_name(
    mailstream_tls_options * o, const char * s)
{
  int r;
  if (!o) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  r = mailstream_tls_string(&o->server_name, s);
  if (!r) {
    o->server_name_set = 1;
  }
  return r;
}

int mailstream_tls_options_set_endpoint(
    mailstream_tls_options * o, const char * s, uint16_t port)
{
  int r;
  if (!o || !port) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  r = set_name(&o->endpoint, s);
  if (!r) {
    o->port = port;
  }
  return r;
}

int mailstream_tls_options_set_verification(
    mailstream_tls_options * o, enum mailstream_tls_verification mode)
{
  if (!o || (mode != MAILSTREAM_TLS_VERIFY_STRICT &&
                mode != MAILSTREAM_TLS_VERIFY_APPLICATION_MANAGED)) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  o->verification = mode;
  return 0;
}

int mailstream_tls_options_set_trust_source(
    mailstream_tls_options * o, enum mailstream_tls_trust_source source)
{
  if (!o || source < MAILSTREAM_TLS_TRUST_DEFAULT ||
      source > MAILSTREAM_TLS_TRUST_DEFAULT_AND_CUSTOM) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  o->trust_source = source;
  return 0;
}

int mailstream_tls_options_add_trust_anchor_der(
    mailstream_tls_options * o, const unsigned char * der, size_t n)
{
  return o ? add_der(o->anchors, der, n) : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

static int set_der(MMAPString ** target, const unsigned char * p, size_t n)
{
  MMAPString * s;
  if (!p || !n || n > 0x7fffffff) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  s = mmap_string_new_len((const char *) p, n);
  if (!s) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  if (*target) {
    volatile char * v = (*target)->str;
    size_t k = (*target)->len;
    while (k--) {
      *v++ = 0;
    }
    mmap_string_free(*target);
  }
  *target = s;
  return 0;
}

int mailstream_tls_options_set_client_certificate_der(
    mailstream_tls_options * o, const unsigned char * p, size_t n)
{
  return o ? set_der(&o->client_cert, p, n) : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

int mailstream_tls_options_set_client_private_key_der(
    mailstream_tls_options * o, const unsigned char * p, size_t n)
{
  return o ? set_der(&o->client_key, p, n) : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

mailstream_tls_options * mailstream_tls_options_copy(
    const mailstream_tls_options * o)
{
  mailstream_tls_options * c = mailstream_tls_options_new();
  if (!c || !o) {
    return c;
  }
  c->verification = o->verification;
  c->trust_source = o->trust_source;
  c->port = o->port;
  c->server_name_set = o->server_name_set;
  mailstream_certificate_chain_free(c->anchors);
  c->anchors = NULL;
  if (mailstream_tls_string(&c->peer_name, o->peer_name) ||
      mailstream_tls_string(&c->server_name, o->server_name) ||
      mailstream_tls_string(&c->endpoint, o->endpoint) ||
      mailstream_tls_string(&c->ca_file, o->ca_file) ||
      mailstream_tls_string(&c->ca_path, o->ca_path) ||
      mailstream_tls_chain_copy(o->anchors, &c->anchors) ||
      (o->client_cert &&
          set_der(&c->client_cert, (unsigned char *) o->client_cert->str,
              o->client_cert->len)) ||
      (o->client_key &&
          set_der(&c->client_key, (unsigned char *) o->client_key->str,
              o->client_key->len)) ||
      (o->exception && mailstream_tls_options_set_exception(c, o->exception))) {
    mailstream_tls_options_free(c);
    return NULL;
  }
  return c;
}

mailstream_tls_result * mailstream_tls_result_new(void)
{
  mailstream_tls_result * r = calloc(1, sizeof(*r));
  if (r) {
    r->status = MAILSTREAM_TLS_ERROR_HANDSHAKE;
  }
  return r;
}

int mailstream_tls_result_status(mailstream_tls_result * r, int status)
{
  if (r) {
    r->status = status;
  }
  return status;
}

void mailstream_tls_result_free(mailstream_tls_result * r)
{
  if (!r) {
    return;
  }
  mailstream_certificate_chain_free(r->chain);
  mailstream_tls_options_free(r->policy);
  free(r);
}

enum mailstream_tls_verdict mailstream_tls_result_get_verdict(
    const mailstream_tls_result * r)
{
  return r ? r->verdict : MAILSTREAM_TLS_NOT_EVALUATED;
}

int mailstream_tls_result_get_status(const mailstream_tls_result * r)
{
  return r ? r->status : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

unsigned int mailstream_tls_result_get_failures(const mailstream_tls_result * r)
{
  return r ? r->failures : 0;
}

long mailstream_tls_result_get_native_error(const mailstream_tls_result * r)
{
  return r ? r->native_error : 0;
}

int mailstream_tls_result_get_backend(
    const mailstream_tls_result * r, enum mailstream_ssl_backend * b)
{
  if (!r || !b || !r->backend_set) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *b = r->backend;
  return 0;
}

const char * mailstream_tls_result_get_peer_name(
    const mailstream_tls_result * r)
{
  return r && r->policy ? r->policy->peer_name : NULL;
}

const char * mailstream_tls_result_get_error_description(
    const mailstream_tls_result * r)
{
  static const char * descriptions[] = {"Success",
      "Invalid TLS argument or missing identity", "Unsupported TLS policy",
      "Out of memory", "Connection failed", "Network timeout",
      "TLS handshake failed", "Invalid TLS configuration",
      "Certificate rejected", "Certificate evaluation failed"};
  int s = mailstream_tls_result_get_status(r);
  return s >= 0 && s <= MAILSTREAM_TLS_ERROR_EVALUATION ? descriptions[s]
                                                        : "Unknown TLS error";
}

int mailstream_tls_result_copy_certificate_chain(
    const mailstream_tls_result * r, carray ** out)
{
  if (!out) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *out = NULL;
  return r ? mailstream_tls_chain_copy(r->chain, out)
           : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

static int tls_exception_matches(
    const mailstream_tls_options *, const mailstream_tls_result *);
int mailstream_tls_check(carray * chain, const mailstream_tls_options * o,
    mailstream_tls_result * r, enum mailstream_ssl_backend backend)
{
  int status;
  r->backend = backend;
  r->backend_set = 1;
  mailstream_certificate_chain_free(r->chain);
  r->chain = chain;
  mailstream_tls_options_free(r->policy);
  r->policy = mailstream_tls_options_copy(o);
  if (!r->policy) {
    return mailstream_tls_result_status(r, MAILSTREAM_TLS_ERROR_MEMORY);
  }
  /* Results never retain secrets or consumable approvals. */
  if (r->policy->client_key) {
    volatile char * p = r->policy->client_key->str;
    size_t n = r->policy->client_key->len;
    while (n--) {
      *p++ = 0;
    }
    mmap_string_free(r->policy->client_key);
    r->policy->client_key = NULL;
  }
  mailstream_tls_exception_free(r->policy->exception);
  r->policy->exception = NULL;
  if (!tls_exception_matches(o, r)) {
    r->verdict = MAILSTREAM_TLS_REJECTED;
    return mailstream_tls_result_status(r, MAILSTREAM_TLS_ERROR_CERTIFICATE);
  }
  if (o->verification == MAILSTREAM_TLS_VERIFY_APPLICATION_MANAGED) {
    return mailstream_tls_result_status(r, 0);
  }
  if (!o->peer_name || !*o->peer_name) {
    return mailstream_tls_result_status(r, MAILSTREAM_TLS_ERROR_ARGUMENT);
  }
  switch (backend) {
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    status = mailstream_tls_verify_openssl(chain, o, r);
    break;
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    status = mailstream_tls_verify_gnutls(chain, o, r);
    break;
  case MAILSTREAM_SSL_BACKEND_CFNETWORK:
    status = mailstream_tls_verify_apple(chain, o, r);
    break;
  default:
    status = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
  }
  if (!status) {
    r->verdict = MAILSTREAM_TLS_TRUSTED;
  } else if (status == MAILSTREAM_TLS_ERROR_CERTIFICATE) {
    r->verdict = MAILSTREAM_TLS_REJECTED;
  } else {
    r->verdict = MAILSTREAM_TLS_EVALUATION_FAILED;
  }
  r->status = status;
  if (status == MAILSTREAM_TLS_ERROR_CERTIFICATE && o->exception) {
    status = mailstream_tls_exception_apply(o, r);
  }
  return mailstream_tls_result_status(r, status);
}

enum mailstream_ssl_backend mailstream_tls_stream_backend(mailstream * s)
{
#ifdef HAVE_OPENSSL
  if (s->low->driver == mailstream_openssl_low_driver()) {
    return MAILSTREAM_SSL_BACKEND_OPENSSL;
  }
#endif
#ifdef HAVE_GNUTLS
  if (s->low->driver == mailstream_gnutls_low_driver()) {
    return MAILSTREAM_SSL_BACKEND_GNUTLS;
  }
#endif
  return MAILSTREAM_SSL_BACKEND_CFNETWORK;
}

int mailstream_tls_copy_peer(mailstream * s, mailstream_tls_peer ** out)
{
  mailstream_tls_peer * p;
  if (!out) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *out = NULL;
  if (!s || !s->low) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  p = calloc(1, sizeof(*p));
  if (!p) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  p->chain = mailstream_get_certificate_chain(s);
  if (!p->chain) {
    free(p);
    return MAILSTREAM_TLS_ERROR_EVALUATION;
  }
  p->backend = mailstream_tls_stream_backend(s);
  *out = p;
  return 0;
}

void mailstream_tls_peer_free(mailstream_tls_peer * p)
{
  if (p) {
    mailstream_certificate_chain_free(p->chain);
    free(p);
  }
}

int mailstream_tls_evaluate(const mailstream_tls_peer * p,
    const mailstream_tls_options * o, mailstream_tls_result ** out)
{
  carray * chain;
  int status;
  if (!out) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *out = NULL;
  if (!p || !o || o->exception) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *out = mailstream_tls_result_new();
  if (!*out) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  status = mailstream_tls_chain_copy(p->chain, &chain);
  if (status) {
    return mailstream_tls_result_status(*out, status);
  }
  return mailstream_tls_check(chain, o, *out, p->backend);
}

void mailstream_tls_context_init(struct mailstream_tls_context * c)
{
  memset(c, 0, sizeof(*c));
  c->active =
      mailstream_tls_get_default_mode() == MAILSTREAM_TLS_DEFAULT_SECURE;
}

void mailstream_tls_context_clear(struct mailstream_tls_context * c)
{
  free(c->name);
  free(c->ca_file);
  free(c->ca_path);
  mailstream_tls_options_free(c->owned_options);
}

void mailstream_tls_context_fail(struct mailstream_tls_context * c, int status)
{
  if (c->result && c->result->status == MAILSTREAM_TLS_ERROR_HANDSHAKE) {
    mailstream_tls_result_status(c->result, status);
  }
}

int mailstream_tls_context_prepare(
    struct mailstream_tls_context * c, enum mailstream_ssl_backend b)
{
  if (!c->active && !c->options) {
    return 0;
  }
  if (!c->options) {
    c->owned_options = mailstream_tls_options_new();
    if (!c->owned_options) {
      return MAILSTREAM_TLS_ERROR_MEMORY;
    }
    c->options = c->owned_options;
    if (mailstream_tls_string(&c->owned_options->peer_name, c->name) ||
        mailstream_tls_string(&c->owned_options->ca_file, c->ca_file) ||
        mailstream_tls_string(&c->owned_options->ca_path, c->ca_path)) {
      return MAILSTREAM_TLS_ERROR_MEMORY;
    }
    if (c->ca_file || c->ca_path) {
      c->owned_options->trust_source = MAILSTREAM_TLS_TRUST_CUSTOM_ONLY;
    }
  }
  if (c->result) {
    c->result->backend = b;
    c->result->backend_set = 1;
  }
  if (c->result && c->result->status != MAILSTREAM_TLS_ERROR_HANDSHAKE) {
    return c->result->status;
  }
  if (c->error) {
    mailstream_tls_result_status(c->result, c->error);
    return c->error;
  }
  if (c->options->verification == MAILSTREAM_TLS_VERIFY_STRICT &&
      (!c->options->peer_name || !*c->options->peer_name)) {
    mailstream_tls_result_status(c->result, MAILSTREAM_TLS_ERROR_ARGUMENT);
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  return 0;
}

int mailstream_tls_context_check(struct mailstream_tls_context * c,
    carray * chain, enum mailstream_ssl_backend b)
{
  mailstream_tls_result * r = c->result;
  int status;
  if (!r) {
    r = mailstream_tls_result_new();
  }
  if (!r) {
    mailstream_certificate_chain_free(chain);
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  status = mailstream_tls_check(chain, c->options, r, b);
  if (!c->result) {
    mailstream_tls_result_free(r);
  }
  return status;
}

/* The authorization is immutable apart from atomic ownership and consumption. */
#ifdef _MSC_VER
#include <windows.h>
static long tls_atomic_add(volatile long * p, long n)
{
  return InterlockedExchangeAdd(p, n) + n;
}

static int tls_consume(volatile long * p)
{
  return InterlockedCompareExchange(p, 1, 0) == 0;
}
#else
static long tls_atomic_add(volatile long * p, long n)
{
  return __sync_add_and_fetch(p, n);
}

static int tls_consume(volatile long * p)
{
  return __sync_bool_compare_and_swap(p, 0, 1);
}
#endif
struct mailstream_tls_exception {
  volatile long references, consumed;
  mailstream_tls_options * policy;
  MMAPString * leaf;
  enum mailstream_ssl_backend backend;
  unsigned int failures;
};

static int same_string(const char * a, const char * b)
{
  return a && b ? strcmp(a, b) == 0 : a == b;
}

static int same_der(const MMAPString * a, const MMAPString * b)
{
  return a && b ? a->len == b->len && !memcmp(a->str, b->str, a->len) : a == b;
}

static int same_policy(
    const mailstream_tls_options * a, const mailstream_tls_options * b)
{
  unsigned int i;
  if (!same_string(a->peer_name, b->peer_name) ||
      !same_string(a->endpoint, b->endpoint) || a->port != b->port ||
      a->verification != b->verification ||
      a->trust_source != b->trust_source ||
      a->server_name_set != b->server_name_set ||
      !same_string(a->server_name, b->server_name) ||
      !same_string(a->ca_file, b->ca_file) ||
      !same_string(a->ca_path, b->ca_path) ||
      !same_der(a->client_cert, b->client_cert) ||
      carray_count(a->anchors) != carray_count(b->anchors)) {
    return 0;
  }
  for (i = 0; i < carray_count(a->anchors); i++) {
    if (!same_der(carray_get(a->anchors, i), carray_get(b->anchors, i))) {
      return 0;
    }
  }
  return 1;
}

int mailstream_tls_exception_create(const mailstream_tls_result * r,
    unsigned int f, mailstream_tls_exception ** out)
{
  mailstream_tls_exception * e;
  MMAPString * leaf;
  if (!out) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  *out = NULL;
  if (!r || r->status != MAILSTREAM_TLS_ERROR_CERTIFICATE ||
      r->verdict != MAILSTREAM_TLS_REJECTED || !r->policy ||
      !r->policy->endpoint || !r->policy->port || !r->policy->peer_name ||
      !r->backend_set || !r->chain || !carray_count(r->chain) || !f ||
      f != r->failures) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  if (!r->complete || (f & ~(MAILSTREAM_TLS_FAILURE_UNTRUSTED |
                               MAILSTREAM_TLS_FAILURE_IDENTITY |
                               MAILSTREAM_TLS_FAILURE_EXPIRED |
                               MAILSTREAM_TLS_FAILURE_NOT_YET_VALID))) {
    return MAILSTREAM_TLS_ERROR_UNSUPPORTED;
  }
  e = calloc(1, sizeof(*e));
  if (!e) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  e->references = 1;
  e->backend = r->backend;
  e->failures = f;
  e->policy = mailstream_tls_options_copy(r->policy);
  leaf = carray_get(r->chain, 0);
  e->leaf = mmap_string_new_len(leaf->str, leaf->len);
  if (!e->policy || !e->leaf) {
    mailstream_tls_exception_free(e);
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  *out = e;
  return 0;
}

void mailstream_tls_exception_free(mailstream_tls_exception * e)
{
  if (!e || tls_atomic_add(&e->references, -1) != 0) {
    return;
  }
  mailstream_tls_options_free(e->policy);
  if (e->leaf) {
    mmap_string_free(e->leaf);
  }
  free(e);
}

int mailstream_tls_options_set_exception(
    mailstream_tls_options * o, mailstream_tls_exception * e)
{
  if (!o) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  if (e) {
    tls_atomic_add(&e->references, 1);
  }
  mailstream_tls_exception_free(o->exception);
  o->exception = e;
  return 0;
}

int mailstream_tls_exception_begin(mailstream_tls_exception * e)
{
  return !e || tls_consume(&e->consumed) ? 0 : MAILSTREAM_TLS_ERROR_ARGUMENT;
}

static int tls_exception_matches(
    const mailstream_tls_options * o, const mailstream_tls_result * r)
{
  mailstream_tls_exception * e = o->exception;
  return !e ||
         (tls_atomic_add(&e->consumed, 0) == 1 && e->backend == r->backend &&
             same_policy(o, e->policy) && r->chain && carray_count(r->chain) &&
             same_der(e->leaf, carray_get(r->chain, 0)));
}

int mailstream_tls_exception_apply(
    const mailstream_tls_options * o, mailstream_tls_result * r)
{
  if (!o->exception || !r->complete || !r->failures ||
      (r->failures & ~o->exception->failures) || !tls_exception_matches(o, r)) {
    return MAILSTREAM_TLS_ERROR_CERTIFICATE;
  }
  r->verdict = MAILSTREAM_TLS_ACCEPTED_BY_EXCEPTION;
  return MAILSTREAM_TLS_OK;
}
