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
 * $Id: mailsmtp_socket.c,v 1.19 2009/12/19 00:57:31 hoa Exp $
 */

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#include "mailsmtp_socket.h"

#include "mailsmtp.h"

#include "mailstream_cfstream.h"
#include "mailstream_tls_internal.h"
#include "connect.h"

#include <stdlib.h>
#ifdef HAVE_NETINET_IN_H
#	include <netinet/in.h>
#endif
#ifdef HAVE_UNISTD_H
#	include <unistd.h>
#endif

#define DEFAULT_SMTP_PORT 25
#define SERVICE_NAME_SMTP "smtp"
#define SERVICE_TYPE_TCP "tcp"

int mailsmtp_socket_connect(mailsmtp * session,
    const char * server, uint16_t port)
{
  enum mailstream_socket_connect_error connect_error;
  mailstream * stream;

  if (port == 0) {
    port = mail_get_service_port(SERVICE_NAME_SMTP, SERVICE_TYPE_TCP);
    if (port == 0)
      port = DEFAULT_SMTP_PORT;
  }

  stream = mailstream_socket_connect_timeout(server, port,
      session->smtp_timeout, &connect_error);
  if (stream == NULL) {
    if (connect_error == MAILSTREAM_SOCKET_CONNECT_ERROR_MEMORY)
      return MAILSMTP_ERROR_MEMORY;
    return MAILSMTP_ERROR_CONNECTION_REFUSED;
  }

  return mailsmtp_connect(session, stream);
}

static int mailsmtp_cfsocket_starttls(mailsmtp * session, const char * server_name);

int mailsmtp_socket_starttls(mailsmtp * session)
{
  return mailsmtp_socket_starttls_with_callback(session, NULL, NULL);
}

int mailsmtp_socket_starttls_with_callback(mailsmtp * session,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  return mailsmtp_socket_starttls_with_server_name_callback(session, NULL, callback, data);
}

int mailsmtp_socket_starttls_with_server_name(mailsmtp * session,
    const char * server_name)
{
  return mailsmtp_socket_starttls_with_server_name_callback(session, server_name, NULL, NULL);
}

int mailsmtp_socket_starttls_with_server_name_callback(mailsmtp * session,
    const char * server_name,
    void (* callback)(struct mailstream_ssl_context * ssl_context, void * data), void * data)
{
  int r;
  int fd;
  mailstream_low * low;
  mailstream_low * new_low;

  if (!server_name &&
      mailstream_tls_get_default_mode() == MAILSTREAM_TLS_DEFAULT_SECURE) {
    server_name = mailstream_socket_peer_name(session->stream, NULL);
  }
  low = mailstream_get_low(session->stream);
  if (low->driver == mailstream_cfstream_driver) {
    // won't use callback
    return mailsmtp_cfsocket_starttls(session, server_name);
  }
  
  r = mailesmtp_starttls(session);
  if (r != MAILSMTP_NO_ERROR)
    return r;

  fd = mailstream_low_get_fd(low);
  if (fd == -1)
    return MAILSMTP_ERROR_STREAM;

  new_low = mailstream_low_tls_open_with_server_name_callback_timeout(fd,
      session->smtp_timeout, server_name, callback, data);
  if (new_low == NULL) {
    if (mailstream_tls_get_default_mode() == MAILSTREAM_TLS_DEFAULT_SECURE) {
      mailstream_close(session->stream);
      session->stream = NULL;
    }
    return MAILSMTP_ERROR_SSL;
  }

  mailstream_low_free(low);
  mailstream_set_low(session->stream, new_low);

  return MAILSMTP_NO_ERROR;
}

static int mailsmtp_cfsocket_starttls(mailsmtp * session, const char * server_name)
{
  int r;
  
  r = mailesmtp_starttls(session);
  if (r != MAILSMTP_NO_ERROR)
    return r;
  
  if (server_name != NULL)
    mailstream_cfstream_set_ssl_peer_name(session->stream, server_name);
  mailstream_cfstream_set_ssl_verification_mask(session->stream, MAILSTREAM_CFSTREAM_SSL_NO_VERIFICATION);
  r = mailstream_cfstream_set_ssl_enabled(session->stream, 1);
  if (r < 0) {
    if (mailstream_tls_get_default_mode() == MAILSTREAM_TLS_DEFAULT_SECURE) {
      mailstream_close(session->stream);
      session->stream = NULL;
    }
    return MAILSMTP_ERROR_SSL;
  }
  
  return MAILSMTP_NO_ERROR;
}

int mailsmtp_socket_starttls_with_options(mailsmtp * session,
    const mailstream_tls_options * options, mailstream_tls_result ** result)
{
  int status;
  if (result) {
    *result = NULL;
  }
  if (!session || !session->stream || !result) {
    return MAILSMTP_ERROR_STREAM;
  }
  status = mailesmtp_starttls(session);
  if (status != MAILSMTP_NO_ERROR) {
    return status;
  }
  status = mailstream_tls_upgrade_with_options(
      &session->stream, session->smtp_timeout, options, result);
  return status ? MAILSMTP_ERROR_SSL : MAILSMTP_NO_ERROR;
}
