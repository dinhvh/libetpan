/*
 * Provider-neutral TLS stream dispatch for libEtPan.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "mailstream_ssl.h"
#include "mailstream_openssl.h"
#include "mailstream_gnutls.h"
#include "mailstream_cfstream.h"
#include "mailstream.h"
#include "mailstream_low.h"
#include "mailstream_types.h"
#include "connect.h"
#include "mailstream_tls_internal.h"
#include <string.h>

#include <stdlib.h>

#ifdef WIN32
#include <win_etpan.h>
#elif defined(HAVE_UNISTD_H)
#include <unistd.h>
#endif

struct mailstream_ssl_context {
  enum mailstream_ssl_backend backend;
  void * provider_context;
};

struct mailstream_ssl_callback_data {
  enum mailstream_ssl_backend backend;
  const char * server_name;
  void (* callback)(struct mailstream_ssl_context *, void *);
  void * callback_data;
};

static int selected_backend_was_set = 0;
static enum mailstream_ssl_backend selected_backend =
#if HAVE_CFNETWORK
  MAILSTREAM_SSL_BACKEND_CFNETWORK;
#elif defined(HAVE_OPENSSL)
  MAILSTREAM_SSL_BACKEND_OPENSSL;
#else
  MAILSTREAM_SSL_BACKEND_GNUTLS;
#endif

mailstream * mailstream_ssl_connect_timeout(const char * server,
    uint16_t port, time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *),
    void * callback_data, enum mailstream_ssl_connect_error * error)
{
  mailstream * stream;
  int fd;

  if (error != NULL)
    * error = MAILSTREAM_SSL_CONNECT_ERROR_CONNECTION_REFUSED;

#if HAVE_CFNETWORK
  if (mailstream_ssl_get_backend() == MAILSTREAM_SSL_BACKEND_CFNETWORK &&
      callback == NULL) {
    int r;

    stream = mailstream_cfstream_open_timeout(server, port, timeout);
    if (stream == NULL)
      return NULL;

    mailstream_cfstream_set_ssl_level(stream,
        MAILSTREAM_CFSTREAM_SSL_LEVEL_NEGOCIATED_SSL);
    mailstream_cfstream_set_ssl_peer_name(stream, server);
    mailstream_cfstream_set_ssl_verification_mask(stream,
        MAILSTREAM_CFSTREAM_SSL_NO_VERIFICATION);
    r = mailstream_cfstream_set_ssl_enabled(stream, 1);
    if (r < 0) {
      mailstream_close(stream);
      if (error != NULL)
        * error = MAILSTREAM_SSL_CONNECT_ERROR_SSL;
      return NULL;
    }

    if (error != NULL)
      * error = MAILSTREAM_SSL_CONNECT_NO_ERROR;
    return stream;
  }
#endif

  fd = mail_tcp_connect_timeout(server, port, timeout);
  if (fd == -1)
    return NULL;

  stream = mailstream_ssl_open_with_server_name_callback_timeout(fd, timeout,
      server, callback, callback_data);
  if (stream == NULL) {
#ifdef WIN32
    closesocket(fd);
#else
    close(fd);
#endif
    if (error != NULL)
      * error = MAILSTREAM_SSL_CONNECT_ERROR_SSL;
    return NULL;
  }

  if (error != NULL)
    * error = MAILSTREAM_SSL_CONNECT_NO_ERROR;
  return stream;
}

static int mailstream_ssl_socket_backend_is_available(
    enum mailstream_ssl_backend backend)
{
  switch (backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return 1;
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return 1;
#endif
  default:
    return 0;
  }
}

static enum mailstream_ssl_backend mailstream_ssl_default_socket_backend(void)
{
#ifdef HAVE_OPENSSL
  return MAILSTREAM_SSL_BACKEND_OPENSSL;
#elif defined(HAVE_GNUTLS)
  return MAILSTREAM_SSL_BACKEND_GNUTLS;
#else
  return MAILSTREAM_SSL_BACKEND_CFNETWORK;
#endif
}

static enum mailstream_ssl_backend mailstream_ssl_selected_socket_backend(void)
{
  if (mailstream_ssl_socket_backend_is_available(selected_backend))
    return selected_backend;
  return mailstream_ssl_default_socket_backend();
}

int mailstream_ssl_backend_is_available(enum mailstream_ssl_backend backend)
{
  if (backend == MAILSTREAM_SSL_BACKEND_CFNETWORK) {
#if HAVE_CFNETWORK
    return 1;
#else
    return 0;
#endif
  }
  return mailstream_ssl_socket_backend_is_available(backend);
}

int mailstream_ssl_set_backend(enum mailstream_ssl_backend backend)
{
  if (!mailstream_ssl_backend_is_available(backend))
    return -1;

  selected_backend = backend;
  selected_backend_was_set = 1;
#if HAVE_CFNETWORK
  mailstream_cfstream_enabled =
    (backend == MAILSTREAM_SSL_BACKEND_CFNETWORK);
#endif
  return 0;
}

enum mailstream_ssl_backend mailstream_ssl_get_backend(void)
{
#if HAVE_CFNETWORK
  if (!selected_backend_was_set && mailstream_cfstream_enabled)
    return MAILSTREAM_SSL_BACKEND_CFNETWORK;
#endif
  return selected_backend;
}

static void mailstream_ssl_provider_callback(
    struct mailstream_ssl_context * provider_context,
    void * data)
{
  struct mailstream_ssl_callback_data * callback_data = data;
  struct mailstream_ssl_context context;

  context.backend = callback_data->backend;
  context.provider_context = provider_context;

  if (callback_data->server_name != NULL)
    mailstream_ssl_set_server_name(&context, callback_data->server_name);
  if (callback_data->callback != NULL)
    callback_data->callback(&context, callback_data->callback_data);
}

static mailstream_low * mailstream_low_ssl_open_full(int fd, int starttls,
    time_t timeout, const char * server_name,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  enum mailstream_ssl_backend backend;
  struct mailstream_ssl_callback_data callback_data;

  backend = mailstream_ssl_selected_socket_backend();
  callback_data.backend = backend;
  callback_data.server_name = server_name;
  callback_data.callback = callback;
  callback_data.callback_data = data;

  switch (backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_open_low(fd, starttls, timeout,
        mailstream_ssl_provider_callback, &callback_data);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_open_low(fd, starttls, timeout,
        mailstream_ssl_provider_callback, &callback_data);
#endif
  default:
    return NULL;
  }
}

mailstream_low * mailstream_low_ssl_open(int fd)
{
  return mailstream_low_ssl_open_timeout(fd, 0);
}

mailstream_low * mailstream_low_tls_open(int fd)
{
  return mailstream_low_tls_open_timeout(fd, 0);
}

mailstream_low * mailstream_low_ssl_open_timeout(int fd, time_t timeout)
{
  return mailstream_low_ssl_open_full(fd, 0, timeout, NULL, NULL, NULL);
}

mailstream_low * mailstream_low_tls_open_timeout(int fd, time_t timeout)
{
  return mailstream_low_ssl_open_full(fd, 1, timeout, NULL, NULL, NULL);
}

mailstream_low * mailstream_low_ssl_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_ssl_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream_low * mailstream_low_ssl_open_with_callback_timeout(int fd,
    time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_ssl_open_full(fd, 0, timeout, NULL, callback, data);
}

mailstream_low * mailstream_low_tls_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_tls_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream_low * mailstream_low_tls_open_with_callback_timeout(int fd,
    time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_ssl_open_full(fd, 1, timeout, NULL, callback, data);
}

mailstream_low * mailstream_low_ssl_open_with_server_name_callback_timeout(
    int fd, time_t timeout, const char * server_name,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_ssl_open_full(fd, 0, timeout, server_name,
      callback, data);
}

mailstream_low * mailstream_low_tls_open_with_server_name_callback_timeout(
    int fd, time_t timeout, const char * server_name,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_low_ssl_open_full(fd, 1, timeout, server_name,
      callback, data);
}

mailstream * mailstream_ssl_open(int fd)
{
  return mailstream_ssl_open_timeout(fd, 0);
}

mailstream * mailstream_ssl_open_timeout(int fd, time_t timeout)
{
  return mailstream_ssl_open_with_callback_timeout(fd, timeout, NULL, NULL);
}

mailstream * mailstream_ssl_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  return mailstream_ssl_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream * mailstream_ssl_open_with_callback_timeout(int fd,
    time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  mailstream_low * low;
  mailstream * stream;

  low = mailstream_low_ssl_open_with_callback_timeout(fd, timeout,
      callback, data);
  if (low == NULL)
    return NULL;

  stream = mailstream_new(low, 8192);
  if (stream == NULL)
    mailstream_low_close(low);
  return stream;
}

mailstream * mailstream_ssl_open_with_server_name_callback_timeout(int fd,
    time_t timeout, const char * server_name,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  mailstream_low * low;
  mailstream * stream;

  low = mailstream_low_ssl_open_with_server_name_callback_timeout(fd,
      timeout, server_name, callback, data);
  if (low == NULL)
    return NULL;

  stream = mailstream_new(low, 8192);
  if (stream == NULL)
    mailstream_low_close(low);
  return stream;
}

static enum mailstream_ssl_backend mailstream_ssl_backend_for_stream(
    mailstream * stream)
{
  mailstream_low * low;

  if (stream == NULL)
    return MAILSTREAM_SSL_BACKEND_CFNETWORK;
  low = mailstream_get_low(stream);
  if (low == NULL)
    return MAILSTREAM_SSL_BACKEND_CFNETWORK;
#ifdef HAVE_OPENSSL
  if (low->driver == mailstream_openssl_low_driver())
    return MAILSTREAM_SSL_BACKEND_OPENSSL;
#endif
#ifdef HAVE_GNUTLS
  if (low->driver == mailstream_gnutls_low_driver())
    return MAILSTREAM_SSL_BACKEND_GNUTLS;
#endif
  return MAILSTREAM_SSL_BACKEND_CFNETWORK;
}

ssize_t mailstream_ssl_get_certificate(mailstream * stream,
    unsigned char ** cert_der)
{
  switch (mailstream_ssl_backend_for_stream(stream)) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_get_certificate(stream, cert_der);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_get_certificate(stream, cert_der);
#endif
  default:
    return -1;
  }
}

int mailstream_ssl_set_client_certicate(struct mailstream_ssl_context * context,
    char * filename)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_set_client_certicate(
        context->provider_context, filename);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_set_client_certicate(
        context->provider_context, filename);
#endif
  default:
    return -1;
  }
}

int mailstream_ssl_set_client_certificate_data(
    struct mailstream_ssl_context * context, unsigned char * der, size_t length)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_set_client_certificate_data(
        context->provider_context, der, length);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_set_client_certificate_data(
        context->provider_context, der, length);
#endif
  default:
    return -1;
  }
}

int mailstream_ssl_set_client_private_key_data(
    struct mailstream_ssl_context * context, unsigned char * der, size_t length)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_set_client_private_key_data(
        context->provider_context, der, length);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_set_client_private_key_data(
        context->provider_context, der, length);
#endif
  default:
    return -1;
  }
}

int mailstream_ssl_set_server_certicate(struct mailstream_ssl_context * context,
    char * ca_file, char * ca_path)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_set_server_certicate(
        context->provider_context, ca_file, ca_path);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_set_server_certicate(
        context->provider_context, ca_file, ca_path);
#endif
  default:
    return -1;
  }
}

int mailstream_ssl_set_server_name(struct mailstream_ssl_context * context,
    const char * hostname)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_set_server_name(
        context->provider_context, hostname);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_set_server_name(
        context->provider_context, hostname);
#endif
  default:
    return -1;
  }
}

void mailstream_ssl_set_server_name_callback(
    struct mailstream_ssl_context * context, void * data)
{
  mailstream_ssl_set_server_name(context, data);
}

void * mailstream_ssl_get_openssl_ssl_ctx(
    struct mailstream_ssl_context * context)
{
  if (context == NULL ||
      context->backend != MAILSTREAM_SSL_BACKEND_OPENSSL)
    return NULL;
#ifdef HAVE_OPENSSL
  return mailstream_openssl_ssl_get_openssl_ssl_ctx(
      context->provider_context);
#else
  return NULL;
#endif
}

int mailstream_ssl_get_fd(struct mailstream_ssl_context * context)
{
  if (context == NULL)
    return -1;
  switch (context->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    return mailstream_openssl_ssl_get_fd(context->provider_context);
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    return mailstream_gnutls_ssl_get_fd(context->provider_context);
#endif
  default:
    return -1;
  }
}

void mailstream_openssl_init_not_required(void)
{
#ifdef HAVE_OPENSSL
  mailstream_openssl_ssl_init_not_required();
#endif
}

void mailstream_gnutls_init_not_required(void)
{
#ifdef HAVE_GNUTLS
  mailstream_gnutls_ssl_init_not_required();
#endif
}

void mailstream_ssl_init_not_required(void)
{
  switch (mailstream_ssl_selected_socket_backend()) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    mailstream_openssl_ssl_init_not_required();
    break;
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    mailstream_gnutls_ssl_init_not_required();
    break;
#endif
  default:
    break;
  }
}

void mailstream_ssl_init_lock(void)
{
  switch (mailstream_ssl_selected_socket_backend()) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    mailstream_openssl_ssl_init_lock();
    break;
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    mailstream_gnutls_ssl_init_lock();
    break;
#endif
  default:
    break;
  }
}

void mailstream_ssl_uninit_lock(void)
{
  switch (mailstream_ssl_selected_socket_backend()) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    mailstream_openssl_ssl_uninit_lock();
    break;
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    mailstream_gnutls_ssl_uninit_lock();
    break;
#endif
  default:
    break;
  }
}

carray /* MMAPString * */ *
mailstream_low_ssl_get_certificate_chain(mailstream_low * stream)
{
  return mailstream_low_get_certificate_chain(stream);
}

/* Additive strict API: no usable stream escapes before the backend's gate. */
struct tls_options_callback {
  const mailstream_tls_options * options;
  mailstream_tls_result * result;
};

void mailstream_ssl_set_tls_options(struct mailstream_ssl_context * c,
    const mailstream_tls_options * o, mailstream_tls_result * r)
{
  switch (c->backend) {
#ifdef HAVE_OPENSSL
  case MAILSTREAM_SSL_BACKEND_OPENSSL:
    mailstream_openssl_set_tls_options(c->provider_context, o, r);
    break;
#endif
#ifdef HAVE_GNUTLS
  case MAILSTREAM_SSL_BACKEND_GNUTLS:
    mailstream_gnutls_set_tls_options(c->provider_context, o, r);
    break;
#endif
  default:
    mailstream_tls_result_status(r, MAILSTREAM_TLS_ERROR_UNSUPPORTED);
  }
}

static void tls_configure(struct mailstream_ssl_context * c, void * data)
{
  struct tls_options_callback * cb = data;
  const mailstream_tls_options * o = cb->options;
  mailstream_ssl_set_tls_options(c, o, cb->result);
  if (o->client_cert &&
      mailstream_ssl_set_client_certificate_data(
          c, (unsigned char *) o->client_cert->str, o->client_cert->len) < 0) {
    mailstream_tls_result_status(
        cb->result, MAILSTREAM_TLS_ERROR_CONFIGURATION);
  }
  if (o->client_key &&
      mailstream_ssl_set_client_private_key_data(
          c, (unsigned char *) o->client_key->str, o->client_key->len) < 0) {
    mailstream_tls_result_status(
        cb->result, MAILSTREAM_TLS_ERROR_CONFIGURATION);
  }
}

static int tls_options_resolve(const mailstream_tls_options * input,
    const char * host, uint16_t port, mailstream_tls_options ** out,
    mailstream_tls_result ** result)
{
  mailstream_tls_options * o;
  int status = 0;
  *result = mailstream_tls_result_new();
  *out = NULL;
  if (!*result) {
    return MAILSTREAM_TLS_ERROR_MEMORY;
  }
  o = mailstream_tls_options_copy(input);
  if (!o) {
    return mailstream_tls_result_status(*result, MAILSTREAM_TLS_ERROR_MEMORY);
  }
  *out = o;
  if (!o->peer_name && host) {
    status = mailstream_tls_options_set_peer_name(o, host);
  }
  if (!status && host) {
    status = mailstream_tls_options_set_endpoint(o, host, port);
  }
  if (!status && o->verification == MAILSTREAM_TLS_VERIFY_STRICT &&
      (!o->peer_name || !*o->peer_name)) {
    status = MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  if (!status) {
    status = mailstream_tls_exception_begin(o->exception);
  }
  if (!status &&
      !mailstream_ssl_backend_is_available(mailstream_ssl_get_backend())) {
    status = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
  }
  mailstream_tls_result_status(
      *result, status ? status : MAILSTREAM_TLS_ERROR_HANDSHAKE);
  return status;
}

static mailstream_low * tls_open_low(int fd, time_t timeout, int upgrade,
    const mailstream_tls_options * o, mailstream_tls_result * r)
{
  struct tls_options_callback cb;
  const char * sni = o->server_name_set ? o->server_name : o->peer_name;
  cb.options = o;
  cb.result = r;
  /* Only DNS names belong in SNI. IPv4 digits/dots and IPv6 literals do not. */
  if (sni && (strchr(sni, ':') || strspn(sni, "0123456789.") == strlen(sni))) {
    sni = NULL;
  }
  return mailstream_low_ssl_open_full(
      fd, upgrade, timeout, sni, tls_configure, &cb);
}

static int tls_open_resolved(int fd, time_t timeout,
    const mailstream_tls_options * o, mailstream ** out,
    mailstream_tls_result * r)
{
  mailstream_low placeholder, *low;
  mailstream * s;
  memset(&placeholder, 0, sizeof(placeholder));
  s = mailstream_new(&placeholder, 8192);
  if (!s) {
    return mailstream_tls_result_status(r, MAILSTREAM_TLS_ERROR_MEMORY);
  }
  low = tls_open_low(fd, timeout, 0, o, r);
  if (!low) {
    free(s->read_buffer);
    free(s->write_buffer);
    free(s);
    if (r->status == MAILSTREAM_TLS_OK) {
      r->status = MAILSTREAM_TLS_ERROR_MEMORY;
    }
    return r->status;
  }
  mailstream_set_low(s, low);
  *out = s;
  return mailstream_tls_result_status(r, 0);
}

int mailstream_ssl_open_with_options(int fd, time_t timeout,
    const mailstream_tls_options * input, mailstream ** out,
    mailstream_tls_result ** result)
{
  mailstream_tls_options * o = NULL;
  int status;
  if (out) {
    *out = NULL;
  }
  if (result) {
    *result = NULL;
  }
  if (!out || !result || fd < 0 || timeout < 0) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  status = tls_options_resolve(input, NULL, 0, &o, result);
  if (!status &&
      mailstream_ssl_get_backend() == MAILSTREAM_SSL_BACKEND_CFNETWORK) {
    status = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
  }
  if (!status) {
    status = tls_open_resolved(fd, timeout, o, out, *result);
  }
  mailstream_tls_options_free(o);
  return mailstream_tls_result_status(*result, status);
}

int mailstream_ssl_connect_with_options(const char * server, uint16_t port,
    time_t timeout, const mailstream_tls_options * input, mailstream ** out,
    mailstream_tls_result ** result)
{
  mailstream_tls_options * o = NULL;
  int status, fd;
  if (out) {
    *out = NULL;
  }
  if (result) {
    *result = NULL;
  }
  if (!out || !result || !server || !*server || !port || timeout < 0) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  status = tls_options_resolve(input, server, port, &o, result);
  if (status) {
    goto done;
  }
  if (mailstream_ssl_get_backend() == MAILSTREAM_SSL_BACKEND_CFNETWORK) {
    mailstream * cf = mailstream_cfstream_open_timeout(server, port, timeout);
    if (!cf) {
      status = MAILSTREAM_TLS_ERROR_CONNECTION;
      goto done;
    }
    status = mailstream_cfstream_set_tls_options(cf, o, *result);
    if (status) {
      mailstream_close(cf);
    } else {
      *out = cf;
    }
    goto done;
  }
  fd = mail_tcp_connect_timeout(server, port, timeout);
  if (fd < 0) {
    status = MAILSTREAM_TLS_ERROR_CONNECTION;
    goto done;
  }
  status = tls_open_resolved(fd, timeout, o, out, *result);
  if (status) {
    mailstream_ssl_internal_close_fd(fd);
  }
done:
  mailstream_tls_options_free(o);
  return mailstream_tls_result_status(*result, status);
}

int mailstream_tls_upgrade_with_options(mailstream ** stream, time_t timeout,
    const mailstream_tls_options * input, mailstream_tls_result ** result)
{
  mailstream_tls_options * o = NULL;
  mailstream_low *old, *low;
  int fd, status;
  uint16_t port = 0;
  const char * host;
  if (result) {
    *result = NULL;
  }
  if (!stream || !*stream || !result) {
    return MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  old = mailstream_get_low(*stream);
  host = mailstream_socket_peer_name(*stream, &port);
  status = tls_options_resolve(input, host, port, &o, result);
  if (timeout < 0) {
    status = MAILSTREAM_TLS_ERROR_ARGUMENT;
  }
  if (status) {
    goto done;
  }
  if ((*stream)->read_buffer_len || (*stream)->write_buffer_len) {
    status = MAILSTREAM_TLS_ERROR_ARGUMENT;
    goto done;
  }
  if (old->driver == mailstream_cfstream_driver) {
    mailstream_low_set_timeout(old, timeout);
    if (mailstream_ssl_get_backend() != MAILSTREAM_SSL_BACKEND_CFNETWORK) {
      status = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
    } else {
      status = mailstream_cfstream_set_tls_options(*stream, o, *result);
    }
    goto done;
  }
  if (mailstream_ssl_get_backend() == MAILSTREAM_SSL_BACKEND_CFNETWORK) {
    status = MAILSTREAM_TLS_ERROR_UNSUPPORTED;
    goto done;
  }
  fd = mailstream_low_get_fd(old);
  if (fd < 0) {
    status = MAILSTREAM_TLS_ERROR_ARGUMENT;
    goto done;
  }
  low = tls_open_low(fd, timeout, 1, o, *result);
  if (!low) {
    status = (*result)->status;
    if (!status) {
      status = MAILSTREAM_TLS_ERROR_MEMORY;
    }
    goto done;
  }
  mailstream_low_free(old);
  mailstream_set_low(*stream, low);
  status = 0;
done:
  mailstream_tls_options_free(o);
  if (status) {
    mailstream_close(*stream);
    *stream = NULL;
  }
  return mailstream_tls_result_status(*result, status);
}
