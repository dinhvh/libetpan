/*
 * libEtPan! -- a mail stuff library
 *
 * Copyright (C) 2001, 2005 - DINH Viet Hoa
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the libEtPan! project nor the names of its
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * $Id: mailstream_ssl.c,v 1.77 2011/08/30 19:42:16 colinleroy Exp $
 */

/*
  NOTE :

  The user has to call himself SSL_library_init() if he wants to
  use SSL.
*/

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#ifdef HAVE_OPENSSL

#include "mailstream_ssl.h"
#include "mailstream_ssl_private.h"
#include "mailstream_ssl_internal.h"

#ifdef HAVE_UNISTD_H
#	include <unistd.h>
#endif
#ifdef HAVE_STDLIB_H
#	include <stdlib.h>
#endif
#ifdef HAVE_STRING_H
#	include <string.h>
#endif
/*
  these 3 headers MUST be included before <sys/select.h>
  to insure compatibility with Mac OS X (this is true for 10.2)
*/
#ifdef WIN32
#	include <win_etpan.h>
#else
#	include <sys/time.h>
#	include <sys/types.h>
#   if USE_POLL
#       ifdef HAVE_SYS_POLL_H
#	        include <sys/poll.h>
#       endif
#   else 
#       ifdef HAVE_SELECT_H
#	        include <sys/select.h>
#       endif
#   endif
#endif

/* mailstream_low, ssl */

#  include <openssl/ssl.h>
# ifdef LIBETPAN_REENTRANT
#	 if HAVE_PTHREAD_H
#	  include <pthread.h>
#  elif defined(WIN32)
    void mailprivacy_gnupg_init_lock();
    void mailprivacy_smime_init_lock();
#  endif
#	endif

#include "mmapstring.h"
#include "mailstream_tls_internal.h"
#include "mailstream_cancel.h"

struct mailstream_ssl_context
{
  struct mailstream_tls_context tls;
  int fd;
  SSL_CTX * openssl_ssl_ctx;
  X509* client_x509;
  EVP_PKEY *client_pkey;
# if (OPENSSL_VERSION_NUMBER >= 0x10000000L)
  char * server_name;
# endif /* (OPENSSL_VERSION_NUMBER >= 0x10000000L) */
};

struct mailstream_ssl_server_name_callback_data {
  const char * server_name;
  void (* callback)(struct mailstream_ssl_context * ssl_context, void * data);
  void * callback_data;
};

int mailstream_openssl_ssl_set_server_name(
    struct mailstream_ssl_context * ssl_context, const char * hostname);
static mailstream_low * mailstream_openssl_low_ssl_open_timeout(
    int fd, time_t timeout);
static mailstream_low * mailstream_openssl_low_tls_open_timeout(
    int fd, time_t timeout);
static mailstream * mailstream_openssl_ssl_open_timeout(
    int fd, time_t timeout);
static mailstream * mailstream_openssl_ssl_open_with_callback_timeout(
    int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data);
static mailstream_low * mailstream_openssl_low_ssl_open_with_callback_timeout(
    int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data);
static mailstream_low * mailstream_openssl_low_tls_open_with_callback_timeout(
    int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data);

struct mailstream_ssl_data {
  int fd;
  SSL * ssl_conn;
  SSL_CTX * ssl_ctx;
  struct mailstream_cancel * cancel;
#ifdef WIN32
  HANDLE read_event;
  HANDLE write_event;
#endif
};


#ifdef LIBETPAN_REENTRANT
#	if HAVE_PTHREAD_H
#		define MUTEX_LOCK(x) pthread_mutex_lock(x)
#		define MUTEX_UNLOCK(x) pthread_mutex_unlock(x)
		static pthread_mutex_t ssl_lock = PTHREAD_MUTEX_INITIALIZER;
#	elif (defined WIN32)
#		define MUTEX_LOCK(x) EnterCriticalSection(x);
#		define MUTEX_UNLOCK(x) LeaveCriticalSection(x);
		static CRITICAL_SECTION ssl_lock;
#	else
#		error "What are your threads?"
#	endif
#else
#	define MUTEX_LOCK(x)
#	define MUTEX_UNLOCK(x)
#endif
static int openssl_init_done = 0;

// Used to make OpenSSL thread safe
#if defined (HAVE_PTHREAD_H) && !defined (WIN32) && defined(HAVE_OPENSSL) && defined (LIBETPAN_REENTRANT)
  struct CRYPTO_dynlock_value
  {
      pthread_mutex_t mutex;
  };

  static pthread_mutex_t * s_mutex_buf = NULL;

  static void locking_function(int mode, int n, const char * file, int line)
  {
    if (mode & CRYPTO_LOCK)
      MUTEX_LOCK(&s_mutex_buf[n]);
    else
      MUTEX_UNLOCK(&s_mutex_buf[n]);
  }

  static unsigned long id_function(void)
  {
    return ((unsigned long) pthread_self());
  }

  static struct CRYPTO_dynlock_value *dyn_create_function(const char *file, int line)
  {
    struct CRYPTO_dynlock_value *value;
    
    value = (struct CRYPTO_dynlock_value *) malloc(sizeof(struct CRYPTO_dynlock_value));
    if (!value) {
      goto err;
    }
    pthread_mutex_init(&value->mutex, NULL);
    
    return value;
    
  err:
    return (NULL);
  }

  static void dyn_lock_function(int mode, struct CRYPTO_dynlock_value *l, const char *file, int line)
  {
    if (mode & CRYPTO_LOCK) {
      MUTEX_LOCK(&l->mutex);
    }
    else {
      MUTEX_UNLOCK(&l->mutex);
    }
  }

  static void dyn_destroy_function(struct CRYPTO_dynlock_value *l,const char *file, int line)
  {
    pthread_mutex_destroy(&l->mutex);
    free(l);
  }

  static void mailstream_openssl_reentrant_setup(void)
  {
		int i;
	
    s_mutex_buf = (pthread_mutex_t *) malloc(CRYPTO_num_locks() * sizeof(* s_mutex_buf));
    if(s_mutex_buf == NULL)
      return;
    
    for(i = 0 ; i < CRYPTO_num_locks() ; i++)
      pthread_mutex_init(&s_mutex_buf[i], NULL);
    CRYPTO_set_id_callback(id_function);
    CRYPTO_set_locking_callback(locking_function);
    CRYPTO_set_dynlock_create_callback(dyn_create_function);
    CRYPTO_set_dynlock_lock_callback(dyn_lock_function);
    CRYPTO_set_dynlock_destroy_callback(dyn_destroy_function);
  }
#endif

void mailstream_openssl_ssl_init_lock(void)
{
#if !defined (HAVE_PTHREAD_H) && defined (WIN32) && defined(HAVE_OPENSSL)
  static long volatile mailstream_ssl_init_lock_done = 0;
  if (InterlockedExchange(&mailstream_ssl_init_lock_done, 1) == 0) {
    InitializeCriticalSection(&ssl_lock);
  }
#endif
}

void mailstream_openssl_ssl_uninit_lock(void)
{
#if !defined (HAVE_PTHREAD_H) && defined (WIN32) && defined(HAVE_OPENSSL)
	static long volatile mailstream_ssl_init_lock_done = 0;
	if (InterlockedExchange(&mailstream_ssl_init_lock_done, 1) == 0) {
		DeleteCriticalSection(&ssl_lock);
	}
#endif
}

void mailstream_openssl_ssl_init_not_required(void)
{
  mailstream_openssl_ssl_init_lock();
  MUTEX_LOCK(&ssl_lock);
  openssl_init_done = 1;
  MUTEX_UNLOCK(&ssl_lock);
}

static inline void mailstream_ssl_init(void)
{
  mailstream_openssl_ssl_init_lock();
  MUTEX_LOCK(&ssl_lock);
  if (!openssl_init_done) {
    #if defined (HAVE_PTHREAD_H) && !defined (WIN32) && defined(HAVE_OPENSSL) && defined (LIBETPAN_REENTRANT)
      mailstream_openssl_reentrant_setup();
    #endif
    
    SSL_load_error_strings();
    SSL_library_init();
    OpenSSL_add_all_algorithms();
    
    openssl_init_done = 1;
  }
  MUTEX_UNLOCK(&ssl_lock);
}

static int mailstream_low_ssl_close(mailstream_low * s);
static ssize_t mailstream_low_ssl_read(mailstream_low * s,
				       void * buf, size_t count);
static ssize_t mailstream_low_ssl_write(mailstream_low * s,
					const void * buf, size_t count);
static void mailstream_low_ssl_free(mailstream_low * s);
static int mailstream_low_ssl_get_fd(mailstream_low * s);
static void mailstream_low_ssl_cancel(mailstream_low * s);
static struct mailstream_cancel * mailstream_low_ssl_get_cancel(mailstream_low * s);
static carray /* MMAPString * */ *
mailstream_openssl_low_ssl_get_certificate_chain(mailstream_low * s);

static void mailstream_ssl_server_name_callback(struct mailstream_ssl_context * ssl_context, void * data)
{
  struct mailstream_ssl_server_name_callback_data * callback_data;

  callback_data = data;
  if (callback_data->server_name != NULL)
    mailstream_openssl_ssl_set_server_name(ssl_context, callback_data->server_name);

  if (callback_data->callback != NULL)
    callback_data->callback(ssl_context, callback_data->callback_data);
}

static mailstream_low_driver local_mailstream_ssl_driver = {
  /* mailstream_read */ mailstream_low_ssl_read,
  /* mailstream_write */ mailstream_low_ssl_write,
  /* mailstream_close */ mailstream_low_ssl_close,
  /* mailstream_get_fd */ mailstream_low_ssl_get_fd,
  /* mailstream_free */ mailstream_low_ssl_free,
  /* mailstream_cancel */ mailstream_low_ssl_cancel,
  /* mailstream_get_cancel */ mailstream_low_ssl_get_cancel,
  /* mailstream_get_certificate_chain */ mailstream_openssl_low_ssl_get_certificate_chain,
  /* mailstream_setup_idle */ NULL,
  /* mailstream_unsetup_idle */ NULL,
  /* mailstream_interrupt_idle */ NULL,
};

static mailstream_low_driver * mailstream_openssl_ssl_driver =
  &local_mailstream_ssl_driver;

/* file descriptor must be given in (default) blocking-mode */

void mailstream_openssl_set_tls_options(struct mailstream_ssl_context * c,
    const mailstream_tls_options * o, mailstream_tls_result * r)
{
  c->tls.options = o;
  c->tls.result = r;
}

static struct mailstream_ssl_context * mailstream_ssl_context_new(SSL_CTX * open_ssl_ctx, int fd);
static void mailstream_ssl_context_free(struct mailstream_ssl_context * ssl_ctx);

static int mailstream_openssl_client_cert_cb(SSL *ssl, X509 **x509, EVP_PKEY **pkey)
{
	struct mailstream_ssl_context * ssl_context = (struct mailstream_ssl_context *)SSL_CTX_get_app_data(SSL_get_SSL_CTX(ssl));
	
	if (x509 == NULL || pkey == NULL) {
		return 0;
	}

	if (ssl_context == NULL)
		return 0;

	*x509 = ssl_context->client_x509;
	*pkey = ssl_context->client_pkey;

	if (*x509 && *pkey)
		return 1;
	else
		return 0;
}

static struct mailstream_ssl_data * ssl_data_new_full(int fd, time_t timeout,
	const SSL_METHOD * method, void (* callback)(struct mailstream_ssl_context * ssl_context, void * cb_data),
	void * cb_data)
{
  struct mailstream_ssl_data * ssl_data;
  SSL * ssl_conn;
  int r;
  SSL_CTX * tmp_ctx;
  struct mailstream_cancel * cancel;
  struct mailstream_ssl_context * ssl_context = NULL;
#if SSL_MODE_RELEASE_BUFFERS
  long mode = 0;
#endif
  
  mailstream_ssl_init();
  
  tmp_ctx = SSL_CTX_new(method);
  if (tmp_ctx == NULL)
    goto err;

  ssl_context = mailstream_ssl_context_new(tmp_ctx, fd);
  if (ssl_context == NULL) {
    goto free_ctx;
  }
  if (callback != NULL) {
    callback(ssl_context, cb_data);
  }
  if (mailstream_tls_context_prepare(
          &ssl_context->tls, MAILSTREAM_SSL_BACKEND_OPENSSL)) {
    goto free_ctx;
  }
  if (ssl_context->tls.options) {
    if ((ssl_context->client_x509 || ssl_context->client_pkey ||
            ssl_context->tls.options->client_cert ||
            ssl_context->tls.options->client_key) &&
        (!ssl_context->client_x509 || !ssl_context->client_pkey ||
            X509_check_private_key(
                ssl_context->client_x509, ssl_context->client_pkey) != 1)) {
      mailstream_tls_context_fail(
          &ssl_context->tls, MAILSTREAM_TLS_ERROR_CONFIGURATION);
      goto free_ctx;
    }
    if (ssl_context->client_x509 &&
        (SSL_CTX_use_certificate(tmp_ctx, ssl_context->client_x509) != 1 ||
            SSL_CTX_use_PrivateKey(tmp_ctx, ssl_context->client_pkey) != 1)) {
      mailstream_tls_context_fail(
          &ssl_context->tls, MAILSTREAM_TLS_ERROR_CONFIGURATION);
      goto free_ctx;
    }
    /* One authoritative post-handshake verifier; no application I/O yet. */
    SSL_CTX_set_verify(tmp_ctx, SSL_VERIFY_NONE, NULL);
#ifdef SSL_OP_NO_RENEGOTIATION
    SSL_CTX_set_options(tmp_ctx, SSL_OP_NO_RENEGOTIATION);
#else
    mailstream_tls_context_fail(
        &ssl_context->tls, MAILSTREAM_TLS_ERROR_UNSUPPORTED);
    goto free_ctx;
#endif
    SSL_CTX_set_session_cache_mode(tmp_ctx, SSL_SESS_CACHE_OFF);
  }

  SSL_CTX_set_app_data(tmp_ctx, ssl_context);
  SSL_CTX_set_client_cert_cb(tmp_ctx,
      ssl_context->tls.options ? NULL : mailstream_openssl_client_cert_cb);
  ssl_conn = (SSL *) SSL_new(tmp_ctx);
  if (ssl_conn == NULL)
    goto free_ctx;

#if SSL_MODE_RELEASE_BUFFERS
  mode = SSL_get_mode(ssl_conn);
  SSL_set_mode(ssl_conn, mode | SSL_MODE_RELEASE_BUFFERS);
#endif  

#if (OPENSSL_VERSION_NUMBER >= 0x10000000L)
  if (ssl_context != NULL && ssl_context->server_name != NULL) {
    r = SSL_set_tlsext_host_name(ssl_conn, ssl_context->server_name);
    free(ssl_context->server_name);
    ssl_context->server_name = NULL;
    if (r != 1)
      goto free_ssl_conn;
  }
#endif /* (OPENSSL_VERSION_NUMBER >= 0x10000000L) */

  if (ssl_context->tls.options) {
#ifdef WIN32
    u_long nonblocking = 1;
    if (ioctlsocket(fd, FIONBIO, &nonblocking) == SOCKET_ERROR) {
      goto free_ssl_conn;
    }
#else
    if (mailstream_ssl_internal_prepare_fd(fd) < 0) {
      goto free_ssl_conn;
    }
#endif
  }
  if (SSL_set_fd(ssl_conn, fd) == 0)
    goto free_ssl_conn;
  
again:
  r = SSL_connect(ssl_conn);

  switch(SSL_get_error(ssl_conn, r)) {
  	case SSL_ERROR_WANT_READ:
          r = mailstream_ssl_internal_wait_fd(fd, 1, timeout);
          if (r < 0) {
            if (r == -2) {
              mailstream_tls_context_fail(
                  &ssl_context->tls, MAILSTREAM_TLS_ERROR_TIMEOUT);
            }
            goto free_ssl_conn;
          } else {
            goto again;
          }
        break;
	case SSL_ERROR_WANT_WRITE:
          r = mailstream_ssl_internal_wait_fd(fd, 0, timeout);
          if (r < 0) {
            if (r == -2) {
              mailstream_tls_context_fail(
                  &ssl_context->tls, MAILSTREAM_TLS_ERROR_TIMEOUT);
            }
            goto free_ssl_conn;
          } else {
            goto again;
          }
        break;
  }
  if (r <= 0)
    goto free_ssl_conn;

  if (ssl_context->tls.options) {
    struct mailstream_ssl_data probe_data;
    mailstream_low probe;
    memset(&probe_data, 0, sizeof(probe_data));
    memset(&probe, 0, sizeof(probe));
    probe_data.ssl_conn = ssl_conn;
    probe.data = &probe_data;
    if (mailstream_tls_context_check(&ssl_context->tls,
            mailstream_openssl_low_ssl_get_certificate_chain(&probe),
            MAILSTREAM_SSL_BACKEND_OPENSSL)) {
      goto free_ssl_conn;
    }
  }
  cancel = mailstream_cancel_new();
  if (cancel == NULL)
    goto free_ssl_conn;
  
  r = mailstream_ssl_internal_prepare_fd(fd);
  if (r < 0)
    goto free_cancel;
  
  ssl_data = malloc(sizeof(* ssl_data));
  if (ssl_data == NULL)
    goto free_cancel;
  
  ssl_data->fd = fd;
  ssl_data->ssl_conn = ssl_conn;
  ssl_data->ssl_ctx = tmp_ctx;
  ssl_data->cancel = cancel;
#ifdef WIN32
  ssl_data->read_event = CreateEvent(NULL, TRUE, FALSE, NULL);
  if (ssl_data->read_event == NULL)
    goto free_ssl_data;

  ssl_data->write_event = CreateEvent(NULL, TRUE, FALSE, NULL);
  if (ssl_data->write_event == NULL)
    goto close_read_event;
#endif
  SSL_CTX_set_app_data(tmp_ctx, NULL);
  mailstream_ssl_context_free(ssl_context);

  return ssl_data;

#ifdef WIN32
 close_read_event:
  CloseHandle(ssl_data->read_event);
 free_ssl_data:
  free(ssl_data);
#endif
 free_cancel:
  mailstream_cancel_free(cancel);
 free_ssl_conn:
   if (ssl_context && ssl_context->tls.result &&
       !ssl_context->tls.result->chain) {
     struct mailstream_ssl_data pd;
     mailstream_low pl;
     memset(&pd, 0, sizeof(pd));
     memset(&pl, 0, sizeof(pl));
     pd.ssl_conn = ssl_conn;
     pl.data = &pd;
     ssl_context->tls.result->chain =
         mailstream_openssl_low_ssl_get_certificate_chain(&pl);
   }
  SSL_free(ssl_conn);
 free_ctx:
  SSL_CTX_free(tmp_ctx);
  mailstream_ssl_context_free(ssl_context);
 err:
  return NULL;
}

static struct mailstream_ssl_data * ssl_data_new(int fd, time_t timeout,
	void (* callback)(struct mailstream_ssl_context * ssl_context, void * cb_data), void * cb_data)
{
  return ssl_data_new_full(fd, timeout,
#if (OPENSSL_VERSION_NUMBER >= 0x10100000L)
		TLS_client_method(),
#else
	/* Despite their name the SSLv23_*method() functions have nothing to do
	 * with the availability of SSLv2 or SSLv3. What these functions do is
	 * negotiate with the peer the highest available SSL/TLS protocol version
	 * available. The name is as it is for historic reasons. This is a very
	 * common confusion and is the main reason why these names have been
	 * deprecated in the latest dev version of OpenSSL. */
		SSLv23_client_method(),
#endif
		callback, cb_data);
}


static void  ssl_data_free(struct mailstream_ssl_data * ssl_data)
{
  mailstream_cancel_free(ssl_data->cancel);
#ifdef WIN32
  CloseHandle(ssl_data->read_event);
  CloseHandle(ssl_data->write_event);
#endif
  free(ssl_data);
}

static void  ssl_data_close(struct mailstream_ssl_data * ssl_data)
{
  SSL_free(ssl_data->ssl_conn);
  ssl_data->ssl_conn = NULL;
  SSL_CTX_free(ssl_data->ssl_ctx);
  ssl_data->ssl_ctx  = NULL;
  mailstream_ssl_internal_close_fd(ssl_data->fd);
  ssl_data->fd = -1;
}


static mailstream_low * mailstream_low_ssl_open_full(int fd, int starttls, time_t timeout,
  void (* callback)(struct mailstream_ssl_context * ssl_context, void * cb_data), void * cb_data)
{
  mailstream_low * s;
  struct mailstream_ssl_data * ssl_data;

  ssl_data = ssl_data_new(fd, timeout, callback, cb_data);

  if (ssl_data == NULL)
    goto err;

  s = mailstream_low_new(ssl_data, mailstream_openssl_ssl_driver);
  if (s == NULL)
    goto free_ssl_data;
	mailstream_low_set_timeout(s, timeout);

  return s;

 free_ssl_data:
   SSL_free(ssl_data->ssl_conn);
   SSL_CTX_free(ssl_data->ssl_ctx);
   ssl_data_free(ssl_data);
 err:
  return NULL;
}

mailstream_low * mailstream_openssl_low_ssl_open(int fd)
{
	return mailstream_openssl_low_ssl_open_timeout(fd, 0);
}

mailstream_low * mailstream_openssl_low_tls_open(int fd)
{
	return mailstream_openssl_low_tls_open_timeout(fd, 0);
}

mailstream_low * mailstream_openssl_low_ssl_open_timeout(int fd, time_t timeout)
{
  return mailstream_low_ssl_open_full(fd, 0, timeout, NULL, NULL);
}

mailstream_low * mailstream_openssl_low_tls_open_timeout(int fd, time_t timeout)
{
  return mailstream_low_ssl_open_full(fd, 1, timeout, NULL, NULL);
}

static int mailstream_low_ssl_close(mailstream_low * s)
{
  struct mailstream_ssl_data * ssl_data;

  ssl_data = (struct mailstream_ssl_data *) s->data;
  ssl_data_close(ssl_data);

  return 0;
}

static void mailstream_low_ssl_free(mailstream_low * s)
{
  struct mailstream_ssl_data * ssl_data;

  ssl_data = (struct mailstream_ssl_data *) s->data;
  ssl_data_free(ssl_data);
  s->data = NULL;

  free(s);
}

static int mailstream_low_ssl_get_fd(mailstream_low * s)
{
  struct mailstream_ssl_data * ssl_data;

  ssl_data = (struct mailstream_ssl_data *) s->data;
  return ssl_data->fd;
}

static int wait_read(mailstream_low * s)
{
  struct timeval timeout;
  int cancellation_fd;
  struct mailstream_ssl_data * ssl_data;
  int r;
  int cancelled;
#if defined(WIN32)
  fd_set fds_read;
  HANDLE event;
#elif USE_POLL
  struct pollfd pfd[2];
#else
  fd_set fds_read;
  int max_fd;
#endif

  ssl_data = (struct mailstream_ssl_data *) s->data;
  if (s->timeout == 0) {
    timeout = mailstream_network_delay;
  }
  else {
		timeout.tv_sec = s->timeout;
    timeout.tv_usec = 0;
  }
  

  cancellation_fd = mailstream_cancel_get_fd(ssl_data->cancel);
#if defined(WIN32)
  FD_ZERO(&fds_read);
  FD_SET(cancellation_fd, &fds_read);
  event = ssl_data->read_event;
  ResetEvent(event);
  WSAEventSelect(ssl_data->fd, event, FD_READ | FD_CLOSE);
  FD_SET(event, &fds_read);
  r = WaitForMultipleObjects(fds_read.fd_count, fds_read.fd_array, FALSE, timeout.tv_sec * 1000 + timeout.tv_usec / 1000);
  if (r < WAIT_OBJECT_0 || r >= WAIT_OBJECT_0 + fds_read.fd_count) {
    WSAEventSelect(ssl_data->fd, event, 0);
    return -1;
  }
  
  cancelled = (fds_read.fd_array[r - WAIT_OBJECT_0] == cancellation_fd);
  if (fds_read.fd_array[r - WAIT_OBJECT_0] == event) {
    WSANETWORKEVENTS events;
    if (WSAEnumNetworkEvents(ssl_data->fd, event, &events) == SOCKET_ERROR) {
      WSAEventSelect(ssl_data->fd, event, 0);
      return -1;
    }
  }
  WSAEventSelect(ssl_data->fd, event, 0);
#elif USE_POLL
  pfd[0].fd = ssl_data->fd;
  pfd[0].events = POLLIN;
  pfd[0].revents = 0;

  pfd[1].fd = cancellation_fd;
  pfd[1].events = POLLIN;
  pfd[1].revents = 0;

  r = poll(&pfd[0], 2, timeout.tv_sec * 1000 + timeout.tv_usec / 1000);
  if (r <= 0)
    return -1;
  
  cancelled = pfd[1].revents & POLLIN;
#else
  FD_ZERO(&fds_read);
  FD_SET(cancellation_fd, &fds_read);
  FD_SET(ssl_data->fd, &fds_read);
  max_fd = cancellation_fd > ssl_data->fd ? cancellation_fd : ssl_data->fd;
  r = select(max_fd + 1, &fds_read, NULL, NULL, &timeout);
  if (r <= 0)
      return -1;
  cancelled = FD_ISSET(cancellation_fd, &fds_read);
#endif
  if (cancelled) {
    /* cancelled */
    mailstream_cancel_ack(ssl_data->cancel);
    return -1;
  }
  
  return 0;
}

static ssize_t mailstream_low_ssl_read(mailstream_low * s,
				       void * buf, size_t count)
{
  struct mailstream_ssl_data * ssl_data;
  int r;

  ssl_data = (struct mailstream_ssl_data *) s->data;
  
  if (mailstream_cancel_cancelled(ssl_data->cancel))
    return -1;
  
  while (1) {
    int ssl_r;
    
    r = SSL_read(ssl_data->ssl_conn, buf, (int) count);
    if (r > 0)
      return r;
    
    ssl_r = SSL_get_error(ssl_data->ssl_conn, r);
    switch (ssl_r) {
    case SSL_ERROR_NONE:
      return r;
      
    case SSL_ERROR_ZERO_RETURN:
      return r;
      
    case SSL_ERROR_WANT_READ:
      r = wait_read(s);
      if (r < 0)
        return r;
      break;
      
    default:
      return -1;
    }
  }
}

static int wait_write(mailstream_low * s)
{
  struct timeval timeout;
  int r;
  int cancellation_fd;
  struct mailstream_ssl_data * ssl_data;
  int cancelled;
  int write_enabled;
#if defined(WIN32)
  fd_set fds_read;
  fd_set fds_write;
  HANDLE event;
#elif USE_POLL
  struct pollfd pfd[2];
#else
  fd_set fds_read;
  fd_set fds_write;
  int max_fd;
#endif
  
  ssl_data = (struct mailstream_ssl_data *) s->data;
  if (mailstream_cancel_cancelled(ssl_data->cancel))
    return -1;
 
  if (s->timeout == 0) {
    timeout = mailstream_network_delay;
  }
  else {
		timeout.tv_sec = s->timeout;
    timeout.tv_usec = 0;
  }
  
  cancellation_fd = mailstream_cancel_get_fd(ssl_data->cancel);
#if defined(WIN32)
  FD_ZERO(&fds_read);
  FD_ZERO(&fds_write);
  FD_SET(cancellation_fd, &fds_read);
  event = ssl_data->write_event;
  ResetEvent(event);
  if (WSAEventSelect(ssl_data->fd, event, FD_WRITE | FD_CLOSE) == SOCKET_ERROR)
    return -1;
  FD_SET(event, &fds_read);
  r = WaitForMultipleObjects(fds_read.fd_count, fds_read.fd_array, FALSE, timeout.tv_sec * 1000 + timeout.tv_usec / 1000);
  if (r < WAIT_OBJECT_0 || r >= WAIT_OBJECT_0 + fds_read.fd_count) {
		WSAEventSelect(ssl_data->fd, event, 0);
    return -1;
	}
  
  cancelled = (fds_read.fd_array[r - WAIT_OBJECT_0] == cancellation_fd) /* SEB 20070709 */;
  write_enabled = (fds_read.fd_array[r - WAIT_OBJECT_0] == event);
  if (write_enabled) {
    WSANETWORKEVENTS events;
    if (WSAEnumNetworkEvents(ssl_data->fd, event, &events) == SOCKET_ERROR) {
      WSAEventSelect(ssl_data->fd, event, 0);
      return -1;
    }
    write_enabled = (events.lNetworkEvents & (FD_WRITE | FD_CLOSE)) != 0;
  }
	WSAEventSelect(ssl_data->fd, event, 0);
#elif USE_POLL
  pfd[0].fd = ssl_data->fd;
  pfd[0].events = POLLOUT;
  pfd[0].revents = 0;

  pfd[1].fd = cancellation_fd;
  pfd[1].events = POLLIN;
  pfd[1].revents = 0;

  r = poll(&pfd[0], 2, timeout.tv_sec * 1000 + timeout.tv_usec / 1000);
  if (r <= 0)
    return -1;
 
  cancelled = pfd[1].revents & POLLIN;
  write_enabled = pfd[0].revents & POLLOUT;
#else
  FD_ZERO(&fds_read);
  FD_ZERO(&fds_write);
  FD_SET(cancellation_fd, &fds_read);
  FD_SET(ssl_data->fd, &fds_write);
  
  max_fd = cancellation_fd > ssl_data->fd ? cancellation_fd : ssl_data->fd;
  r = select(max_fd + 1, &fds_read, &fds_write, NULL, &timeout);
  if (r <= 0)
    return -1;

  cancelled = FD_ISSET(cancellation_fd, &fds_read);
  write_enabled = FD_ISSET(ssl_data->fd, &fds_write);
#endif
  
  if (cancelled) {
    /* cancelled */
    mailstream_cancel_ack(ssl_data->cancel);
    return -1;
  }
  
  if (!write_enabled)
    return 0;
  
  return 1;
}

static ssize_t mailstream_low_ssl_write(mailstream_low * s,
					const void * buf, size_t count)
{
  struct mailstream_ssl_data * ssl_data;
  int ssl_r;
  int r;
  
  ssl_data = (struct mailstream_ssl_data *) s->data;
#ifdef WIN32
  {
    u_long nonblocking = 1;

    /* Try the write before waiting: FD_WRITE is only recorded initially
       and after send() returns WSAEWOULDBLOCK. */
    if (ioctlsocket(ssl_data->fd, FIONBIO, &nonblocking) == SOCKET_ERROR)
      return -1;
    for (;;) {
      if (mailstream_cancel_cancelled(ssl_data->cancel))
        return -1;
      r = SSL_write(ssl_data->ssl_conn, buf, (int) count);
      if (r > 0)
        return r;
      ssl_r = SSL_get_error(ssl_data->ssl_conn, r);
      switch (ssl_r) {
      case SSL_ERROR_WANT_WRITE:
        r = wait_write(s);
        break;
      case SSL_ERROR_WANT_READ:
        r = wait_read(s);
        break;
      default:
        return -1;
      }
      if (r < 0)
        return -1;
    }
  }
#else
  r = wait_write(s);
  if (r <= 0)
    return r;
  
  r = SSL_write(ssl_data->ssl_conn, buf, (int) count);
  if (r > 0)
    return r;
  
  ssl_r = SSL_get_error(ssl_data->ssl_conn, r);
  switch (ssl_r) {
  case SSL_ERROR_NONE:
    return r;
    
  case SSL_ERROR_ZERO_RETURN:
    return -1;
    
  case SSL_ERROR_WANT_WRITE:
    return 0;
    
  default:
    return r;
  }
#endif
}

/* mailstream */

mailstream * mailstream_openssl_ssl_open(int fd)
{
  return mailstream_openssl_ssl_open_timeout(fd, 0);
}

mailstream * mailstream_openssl_ssl_open_timeout(int fd, time_t timeout)
{
  return mailstream_openssl_ssl_open_with_callback_timeout(fd, timeout, NULL, NULL);
}

mailstream * mailstream_openssl_ssl_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
	return mailstream_openssl_ssl_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream * mailstream_openssl_ssl_open_with_callback_timeout(int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  mailstream_low * low;
  mailstream * s;

  low = mailstream_openssl_low_ssl_open_with_callback_timeout(fd, timeout, callback, data);
  if (low == NULL)
    goto err;

  s = mailstream_new(low, 8192);
  if (s == NULL)
    goto free_low;

  return s;

 free_low:
  mailstream_low_close(low);
 err:
  return NULL;
}

mailstream * mailstream_openssl_ssl_open_with_server_name_callback_timeout(int fd, time_t timeout,
    const char * server_name,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  struct mailstream_ssl_server_name_callback_data callback_data;

  callback_data.server_name = server_name;
  callback_data.callback = callback;
  callback_data.callback_data = data;

  return mailstream_openssl_ssl_open_with_callback_timeout(fd, timeout,
      mailstream_ssl_server_name_callback, &callback_data);
}

ssize_t mailstream_openssl_ssl_get_certificate(mailstream *stream, unsigned char **cert_DER)
{
  struct mailstream_ssl_data *data = NULL;
  ssize_t len = 0;
  SSL *ssl_conn = NULL;
  X509 *cert = NULL;

  if (cert_DER == NULL || stream == NULL || stream->low == NULL)
    return -1;

  data = stream->low->data;
  if (data == NULL)
    return -1;

  ssl_conn = data->ssl_conn;
  if (ssl_conn == NULL)
    return -1;
  
  cert = SSL_get_peer_certificate(ssl_conn);
  if (cert == NULL)
    return -1;
  
  len = i2d_X509(cert, NULL);
  * cert_DER = malloc(len);
  if (* cert_DER == NULL)
    return -1;

  i2d_X509(cert, cert_DER);

	X509_free(cert);

  return len;
  return -1;
}

static void mailstream_low_ssl_cancel(mailstream_low * s)
{
  struct mailstream_ssl_data * data;
  
  data = s->data;
  mailstream_cancel_notify(data->cancel);
}

mailstream_low * mailstream_openssl_low_ssl_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
	return mailstream_openssl_low_ssl_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream_low * mailstream_openssl_low_ssl_open_with_callback_timeout(int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  return mailstream_low_ssl_open_full(fd, 0, timeout, callback, data);
}

mailstream_low * mailstream_openssl_low_tls_open_with_callback(int fd,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  return mailstream_openssl_low_tls_open_with_callback_timeout(fd, 0, callback, data);
}

mailstream_low * mailstream_openssl_low_tls_open_with_callback_timeout(int fd, time_t timeout,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  return mailstream_low_ssl_open_full(fd, 1, timeout, callback, data);
}

mailstream_low * mailstream_openssl_low_ssl_open_with_server_name_callback_timeout(int fd, time_t timeout,
    const char * server_name,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  struct mailstream_ssl_server_name_callback_data callback_data;

  callback_data.server_name = server_name;
  callback_data.callback = callback;
  callback_data.callback_data = data;

  return mailstream_openssl_low_ssl_open_with_callback_timeout(fd, timeout,
      mailstream_ssl_server_name_callback, &callback_data);
}

mailstream_low * mailstream_openssl_low_tls_open_with_server_name_callback_timeout(int fd, time_t timeout,
    const char * server_name,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  struct mailstream_ssl_server_name_callback_data callback_data;

  callback_data.server_name = server_name;
  callback_data.callback = callback;
  callback_data.callback_data = data;

  return mailstream_openssl_low_tls_open_with_callback_timeout(fd, timeout,
      mailstream_ssl_server_name_callback, &callback_data);
}

int mailstream_openssl_ssl_set_client_certicate(struct mailstream_ssl_context * ssl_context,
    char * filename)
{
  SSL_CTX * ctx = (SSL_CTX *)ssl_context->openssl_ssl_ctx;
  STACK_OF(X509_NAME) *cert_names;
  
  cert_names = SSL_load_client_CA_file(filename);
  if (cert_names != NULL) {
    SSL_CTX_set_client_CA_list(ctx, cert_names);
    return 0;
  }
  else {
    return -1;
  }
}

LIBETPAN_EXPORT
int mailstream_openssl_ssl_set_client_certificate_data(struct mailstream_ssl_context * ssl_context,
    unsigned char *x509_der, size_t len)
{
  X509 *x509 = NULL;
  if (x509_der != NULL && len > 0)
    x509 = d2i_X509(NULL, (const unsigned char **)&x509_der, len);
  ssl_context->client_x509 = (X509 *)x509;
  return 0;
  return -1;
}

int mailstream_openssl_ssl_set_client_private_key_data(struct mailstream_ssl_context * ssl_context,
    unsigned char *pkey_der, size_t len)
{
  EVP_PKEY *pkey = NULL;
  if (pkey_der != NULL && len > 0)
    pkey = d2i_AutoPrivateKey(NULL, (const unsigned char **)&pkey_der, len);
  ssl_context->client_pkey = (EVP_PKEY *)pkey;
  return 0;
  return -1;
}

int mailstream_openssl_ssl_set_server_certicate(struct mailstream_ssl_context * ssl_context, 
    char * CAfile, char * CApath)
{
  SSL_CTX * ctx = (SSL_CTX *)ssl_context->openssl_ssl_ctx;
  if (mailstream_tls_string(&ssl_context->tls.ca_file, CAfile) ||
      mailstream_tls_string(&ssl_context->tls.ca_path, CApath)) {
    ssl_context->tls.error = MAILSTREAM_TLS_ERROR_MEMORY;
  }
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, 0);
  if (!SSL_CTX_load_verify_locations(ctx, CAfile, CApath))
    return -1;
  else
    return 0;
}

LIBETPAN_EXPORT
int mailstream_openssl_ssl_set_server_name(struct mailstream_ssl_context * ssl_context,
    const char * hostname)
{
  int r = -1;
  if (mailstream_tls_string(&ssl_context->tls.name, hostname)) {
    ssl_context->tls.error = MAILSTREAM_TLS_ERROR_MEMORY;
    return -1;
  }

#  if (OPENSSL_VERSION_NUMBER >= 0x10000000L)
  if (hostname != NULL) {
    /* Unfortunately we can't set this in the openssl session yet since it
     * hasn't been created yet; we only have the openssl context at this point.
     * We will set it in the openssl session when we create it, soon after the
     * client callback that we expect to be calling us (since it is the way the
     * client gets our mailstream_ssl_context) returns (see
     * ssl_data_new_full()) but we cannot rely on the client persisting it. We
     * must therefore take a temporary copy here, which we free once we've set
     * it in the openssl session. */
    if (mailstream_tls_string(&ssl_context->server_name, hostname)) {
      ssl_context->tls.error = MAILSTREAM_TLS_ERROR_MEMORY;
      return -1;
    }
  }
  else {
    if (ssl_context->server_name != NULL) {
      free(ssl_context->server_name);
    }
    ssl_context->server_name = NULL;
  }
  r = 0;
#  endif /* (OPENSSL_VERSION_NUMBER >= 0x10000000L) */

  return r;
}

void mailstream_openssl_ssl_set_server_name_callback(struct mailstream_ssl_context * ssl_context,
    void * data)
{
  mailstream_openssl_ssl_set_server_name(ssl_context, (const char *) data);
}

static struct mailstream_ssl_context * mailstream_ssl_context_new(SSL_CTX * open_ssl_ctx, int fd)
{
  struct mailstream_ssl_context * ssl_ctx;
  
  ssl_ctx = malloc(sizeof(* ssl_ctx));
  if (ssl_ctx == NULL)
    return NULL;
  
  ssl_ctx->openssl_ssl_ctx = open_ssl_ctx;
  ssl_ctx->client_x509 = NULL;
  ssl_ctx->client_pkey = NULL;
#if (OPENSSL_VERSION_NUMBER >= 0x10000000L)
  ssl_ctx->server_name = NULL;
#endif /* (OPENSSL_VERSION_NUMBER >= 0x10000000L) */
  ssl_ctx->fd = fd;
  mailstream_tls_context_init(&ssl_ctx->tls);

  return ssl_ctx;
}

static void mailstream_ssl_context_free(struct mailstream_ssl_context * ssl_ctx)
{
  if (ssl_ctx != NULL) {
#if (OPENSSL_VERSION_NUMBER >= 0x10000000L)
    if (ssl_ctx->server_name != NULL) {
      free(ssl_ctx->server_name);
    }
#endif /* (OPENSSL_VERSION_NUMBER >= 0x10000000L) */
    if (ssl_ctx->tls.options) {
      X509_free(ssl_ctx->client_x509);
      EVP_PKEY_free(ssl_ctx->client_pkey);
    }
    mailstream_tls_context_clear(&ssl_ctx->tls);
    free(ssl_ctx);
  }
}

void * mailstream_openssl_ssl_get_openssl_ssl_ctx(struct mailstream_ssl_context * ssl_context)
{
  return ssl_context->openssl_ssl_ctx;
  return 0;
}

int mailstream_openssl_ssl_get_fd(struct mailstream_ssl_context * ssl_context)
{
  return ssl_context->fd;
}

static struct mailstream_cancel * mailstream_low_ssl_get_cancel(mailstream_low * s)
{
  struct mailstream_ssl_data * data;
  
  data = s->data;
  return data->cancel;
}

static void mailstream_low_ssl_certificate_chain_free(
    carray /* MMAPString * */ * result)
{
  unsigned int i;

  if (result == NULL)
    return;

  for(i = 0 ; i < carray_count(result) ; i ++)
    mmap_string_free(carray_get(result, i));
  carray_free(result);
}

carray /* MMAPString * */ *
mailstream_openssl_low_ssl_get_certificate_chain(mailstream_low * s)
{
  struct mailstream_ssl_data * ssl_data;
  carray /* MMAPString * */ * result;
  int skpos;
  STACK_OF(X509) * skx;
  
  ssl_data = (struct mailstream_ssl_data *) s->data;
  if (!(skx = SSL_get_peer_cert_chain(ssl_data->ssl_conn))) {
    return NULL;
  }
  
  result = carray_new(4);
  if (result == NULL)
    return NULL;

  for(skpos = 0 ; skpos < sk_num((_STACK *) skx) ; skpos ++) {
    X509 * x = (X509 *) sk_value((_STACK *) skx, skpos);
    unsigned char * p;
    MMAPString * str;
    int length = i2d_X509(x, NULL);
    if (length <= 0)
      goto err;

    str = mmap_string_sized_new(length);
    if (str == NULL)
      goto err;

    p = (unsigned char *) str->str;
    str->len = length;
    if (i2d_X509(x, &p) != length) {
      mmap_string_free(str);
      goto err;
    }

    if (carray_add(result, str, NULL) < 0) {
      mmap_string_free(str);
      goto err;
    }
  }
  
  return result;

 err:
  mailstream_low_ssl_certificate_chain_free(result);
  return NULL;
}

mailstream_low * mailstream_openssl_open_low(int fd,
    int starttls, time_t timeout,
    void (* callback)(struct mailstream_ssl_context *, void *), void * data)
{
  if (starttls)
    return mailstream_openssl_low_tls_open_with_callback_timeout(
        fd, timeout, callback, data);
  return mailstream_openssl_low_ssl_open_with_callback_timeout(
      fd, timeout, callback, data);
}

mailstream_low_driver * mailstream_openssl_low_driver(void)
{
  return mailstream_openssl_ssl_driver;
}

#endif /* HAVE_OPENSSL */

#include "mailstream_tls_internal.h"
#if defined(HAVE_OPENSSL) && OPENSSL_VERSION_NUMBER >= 0x10101000L
#include <openssl/x509v3.h>
static unsigned int tls_openssl_failure(int error)
{
  switch (error) {
  case X509_V_OK:
    return 0;
  case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
  case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN:
  case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
  case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE:
  case X509_V_ERR_CERT_UNTRUSTED:
    return MAILSTREAM_TLS_FAILURE_UNTRUSTED;
  case X509_V_ERR_CERT_HAS_EXPIRED:
    return MAILSTREAM_TLS_FAILURE_EXPIRED;
  case X509_V_ERR_CERT_NOT_YET_VALID:
    return MAILSTREAM_TLS_FAILURE_NOT_YET_VALID;
  case X509_V_ERR_HOSTNAME_MISMATCH:
  case X509_V_ERR_IP_ADDRESS_MISMATCH:
    return MAILSTREAM_TLS_FAILURE_IDENTITY;
  default:
    return MAILSTREAM_TLS_FAILURE_OTHER;
  }
}

static int tls_openssl_collect(int ok, X509_STORE_CTX * ctx)
{
  mailstream_tls_result * r = X509_STORE_CTX_get_app_data(ctx);
  unsigned int failure;
  if (ok) {
    return 1;
  }
  failure = tls_openssl_failure(X509_STORE_CTX_get_error(ctx));
  r->failures |= failure;
  if (!r->native_error) {
    r->native_error = X509_STORE_CTX_get_error(ctx);
  }
  /* Continue gathering overridable policy failures, but never release this
   * connection based on the callback return value: the common gate rejects
   * any recorded failure unless a matching explicit exception is supplied. */
  return failure != MAILSTREAM_TLS_FAILURE_OTHER;
}
#endif
int mailstream_tls_verify_openssl(const carray * chain,
    const mailstream_tls_options * o, mailstream_tls_result * r)
{
#if defined(HAVE_OPENSSL) && OPENSSL_VERSION_NUMBER >= 0x10101000L
  X509_STORE * store = NULL;
  X509_STORE_CTX * ctx = NULL;
  STACK_OF(X509) * certs = NULL;
  X509_VERIFY_PARAM * param;
  ASN1_OCTET_STRING * ip = NULL;
  int status = MAILSTREAM_TLS_ERROR_MEMORY, verified;
  unsigned int i;
  if (!chain || !carray_count((carray *) chain)) {
    return MAILSTREAM_TLS_ERROR_EVALUATION;
  }
  store = X509_STORE_new();
  ctx = X509_STORE_CTX_new();
  certs = sk_X509_new_null();
  if (!store || !ctx || !certs) {
    goto done;
  }
  status = MAILSTREAM_TLS_ERROR_CONFIGURATION;
  if (o->trust_source != MAILSTREAM_TLS_TRUST_CUSTOM_ONLY &&
      X509_STORE_set_default_paths(store) != 1) {
    goto done;
  }
  if (o->ca_file || o->ca_path) {
    if (X509_STORE_load_locations(store, o->ca_file, o->ca_path) != 1) {
      goto done;
    }
  }
  if (o->trust_source == MAILSTREAM_TLS_TRUST_CUSTOM_ONLY &&
      !carray_count(o->anchors) && !o->ca_file && !o->ca_path) {
    goto done;
  }
  if (o->trust_source != MAILSTREAM_TLS_TRUST_DEFAULT) {
    for (i = 0; i < carray_count(o->anchors); i++) {
      MMAPString * s = carray_get(o->anchors, i);
      const unsigned char * p = (const unsigned char *) s->str;
      X509 * cert = d2i_X509(NULL, &p, s->len);
      if (!cert) {
        goto done;
      }
      if (p != (const unsigned char *) s->str + s->len ||
          X509_STORE_add_cert(store, cert) != 1) {
        X509_free(cert);
        goto done;
      }
      X509_free(cert);
    }
  }
  status = MAILSTREAM_TLS_ERROR_EVALUATION;
  for (i = 0; i < carray_count((carray *) chain); i++) {
    MMAPString * s = carray_get((carray *) chain, i);
    const unsigned char * p = (const unsigned char *) s->str;
    X509 * cert = d2i_X509(NULL, &p, s->len);
    if (!cert) {
      goto done;
    }
    if (p != (const unsigned char *) s->str + s->len ||
        !sk_X509_push(certs, cert)) {
      X509_free(cert);
      goto done;
    }
  }
  if (X509_STORE_CTX_init(ctx, store, sk_X509_value(certs, 0), certs) != 1) {
    goto done;
  }
  if (X509_STORE_CTX_set_default(ctx, "ssl_server") != 1) {
    goto done;
  }
  param = X509_STORE_CTX_get0_param(ctx);
  X509_VERIFY_PARAM_set_hostflags(param, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
  ip = a2i_IPADDRESS(o->peer_name);
  if (ip) {
    if (X509_VERIFY_PARAM_set1_ip(
            param, ASN1_STRING_get0_data(ip), ASN1_STRING_length(ip)) != 1) {
      goto done;
    }
  } else if (X509_VERIFY_PARAM_set1_host(param, o->peer_name, 0) != 1) {
    goto done;
  }
  X509_STORE_CTX_set_app_data(ctx, r);
  X509_STORE_CTX_set_verify_cb(ctx, tls_openssl_collect);
  verified = X509_verify_cert(ctx);
  r->complete = verified == 1;
  if (verified < 0) {
    status = MAILSTREAM_TLS_ERROR_EVALUATION;
  } else if (verified != 1 || r->failures) {
    if (!r->failures) {
      r->failures = MAILSTREAM_TLS_FAILURE_OTHER;
    }
    status = MAILSTREAM_TLS_ERROR_CERTIFICATE;
  } else {
    status = 0;
  }
done:
  ASN1_OCTET_STRING_free(ip);
  X509_STORE_CTX_free(ctx);
  X509_STORE_free(store);
  sk_X509_pop_free(certs, X509_free);
  return status;
#else
  (void) chain;
  (void) o;
  (void) r;
  return MAILSTREAM_TLS_ERROR_UNSUPPORTED;
#endif
}
