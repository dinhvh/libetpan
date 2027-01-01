/* Deterministic Winsock/TLS mocks; assembled by test_windows_write_wait.py. */
#include <assert.h>
#include <stddef.h>

#define WIN32 1
#define FALSE 0
#define SOCKET_ERROR (-1)
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define WAIT_FAILED (-1)
#define FD_WRITE 2
#define FD_CLOSE 32
#define FIONBIO 1
#define GNUTLS_E_AGAIN (-2)
#define GNUTLS_E_INTERRUPTED (-4)
#define SSL_ERROR_NONE 0
#define SSL_ERROR_WANT_WRITE 2
#define SSL_ERROR_WANT_READ 3
#define SSL_ERROR_ZERO_RETURN 6
#define SSL_ERROR_SYSCALL 5
#define SEND_WANT_READ (-3)

typedef unsigned long u_long;
typedef int HANDLE;
/* Only a signed byte count is needed by these mocks. Avoid POSIX headers,
   which can also declare select types that conflict with the Windows mocks. */
typedef ptrdiff_t ssize_t;
typedef struct {
  int fd_count;
  int fd_array[4];
} fd_set;
#define FD_ZERO(set) ((set)->fd_count = 0)
#define FD_SET(fd, set) ((set)->fd_array[(set)->fd_count++] = (fd))
struct timeval {
  long tv_sec;
  long tv_usec;
};

typedef struct {
  long lNetworkEvents;
} WSANETWORKEVENTS;
struct mailstream_cancel {
  int cancelled;
  int acknowledged;
};

struct mailstream_ssl_data {
  int rejected;
  int fd;
  struct mailstream_cancel * cancel;
  HANDLE write_event;
  int session;
  int ssl_conn;
};

typedef struct {
  void * data;
  long timeout;
} mailstream_low;
static struct timeval mailstream_network_delay = {60, 0};
static int registration_error, enum_error, event_bits, nonblocking_error;
static int wait_result, read_result, read_waits, waits, enums, registrations;
static int active, nonblocking, send_results[32], sends, last_send;
static int cancel_after_send;
static unsigned long expected_timeout;
static struct mailstream_cancel cancellation;
static struct mailstream_ssl_data data = {0, 30, &cancellation, 20, 40, 50};
static mailstream_low stream = {&data, 3};
static const char payload[] = "command";

static int mailstream_cancel_cancelled(struct mailstream_cancel * cancel)
{
  return cancel->cancelled;
}

static int mailstream_cancel_get_fd(struct mailstream_cancel * cancel)
{
  (void) cancel;
  return 10;
}

static void mailstream_cancel_ack(struct mailstream_cancel * cancel)
{
  cancel->acknowledged++;
}

static int ioctlsocket(int fd, long command, u_long * enabled)
{
  assert(fd == 30 && command == FIONBIO && *enabled == 1);
  nonblocking = 1;
  return nonblocking_error ? SOCKET_ERROR : 0;
}

static int ResetEvent(HANDLE event)
{
  assert(event == 20);
  return 1;
}

static int WSAEventSelect(int fd, HANDLE event, long mask)
{
  assert(fd == 30 && event == 20);
  if (mask != 0) {
    assert(mask == (FD_WRITE | FD_CLOSE));
    registrations++;
    nonblocking = 1;
    if (registration_error) {
      return SOCKET_ERROR;
    }
  }
  active = mask != 0;
  return 0;
}

static int WaitForMultipleObjects(
    int count, const HANDLE * events, int wait_all, unsigned long timeout)
{
  assert(count == 2 && events[0] == 10 && events[1] == 20);
  assert(wait_all == FALSE && timeout == expected_timeout);
  assert(active);
  waits++;
  return wait_result;
}

static int WSAEnumNetworkEvents(int fd, HANDLE event, WSANETWORKEVENTS * events)
{
  assert(fd == 30 && event == 20 && active);
  enums++;
  events->lNetworkEvents = event_bits;
  event_bits = 0;
  return enum_error ? SOCKET_ERROR : 0;
}

static int wait_read(mailstream_low * s)
{
  assert(s == &stream);
  read_waits++;
  return read_result;
}

static int mock_send(const void * buf, size_t count)
{
  assert(nonblocking && !active);
  /* TLS retries must preserve the buffer pointer and size. */
  assert(buf == payload && count == sizeof(payload));
  assert(sends < 32);
  last_send = send_results[sends++];
  if (last_send == GNUTLS_E_AGAIN) {
    event_bits |= FD_WRITE;
  }
  if (cancel_after_send) {
    cancellation.cancelled = 1;
  }
  return last_send;
}
#ifdef TEST_GNUTLS
static int gnutls_record_send(int session, const void * buf, size_t count)
{
  int r;
  assert(session == 40);
  r = mock_send(buf, count);
  return r == SEND_WANT_READ ? GNUTLS_E_AGAIN : r;
}

static int gnutls_record_get_direction(int session)
{
  assert(session == 40);
  return last_send != SEND_WANT_READ;
}
#else
static int SSL_write(int connection, const void * buf, int count)
{
  assert(connection == 50);
  return mock_send(buf, (size_t) count);
}

static int SSL_get_error(int connection, int result)
{
  assert(connection == 50 && result == last_send);
  if (result == GNUTLS_E_AGAIN) {
    return SSL_ERROR_WANT_WRITE;
  }
  if (result == SEND_WANT_READ) {
    return SSL_ERROR_WANT_READ;
  }
  return result == 0 ? SSL_ERROR_ZERO_RETURN : SSL_ERROR_SYSCALL;
}
#endif

/* INSERT_WRITE_FUNCTIONS */

static void reset(void)
{
  size_t i;
  cancellation.cancelled = cancellation.acknowledged = 0;
  registration_error = enum_error = nonblocking_error = cancel_after_send = 0;
  read_waits = waits = enums = registrations = active = nonblocking = sends = 0;
  for (i = 0; i < 32; i++) {
    send_results[i] = sizeof(payload);
  }
  event_bits = FD_WRITE;
  wait_result = WAIT_OBJECT_0 + 1;
  read_result = 0;
  stream.timeout = 3;
  expected_timeout = 3000;
}

static ssize_t write_payload(void)
{
  return mailstream_low_ssl_write(&stream, payload, sizeof(payload));
}

int main(void)
{
  int i;
  /* Keep the baseline compilable so it fails behavior assertions. */
  (void) ioctlsocket;
  (void) wait_read;
#ifdef TEST_GNUTLS
  (void) gnutls_record_get_direction;
#endif

  /* Repeated writable calls need no fresh FD_WRITE notification. */
  reset();
  assert(write_payload() == sizeof(payload));
  assert(write_payload() == sizeof(payload));
  assert(sends == 2 && waits == 0 && registrations == 0);

  /* After a successful send fills the buffer, try again before waiting.
     Repeated backpressure is handled internally, beyond the stream's
     limit of 16 zero-byte writes. */
  reset();
  assert(write_payload() == sizeof(payload));
  sends = 0;
  for (i = 0; i < 20; i++) {
    send_results[i] = GNUTLS_E_AGAIN;
  }
  assert(write_payload() == sizeof(payload));
  assert(sends == 21 && waits == 20 && enums == 20 && !active);

  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  wait_result = WAIT_TIMEOUT;
  assert(write_payload() == -1 && !active && sends == 1 && waits == 1);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  stream.timeout = 0;
  expected_timeout = 60000;
  wait_result = WAIT_TIMEOUT;
  assert(write_payload() == -1 && !active && waits == 1);

  /* TLS writes can also need inbound protocol data. */
  reset();
  send_results[0] = SEND_WANT_READ;
  assert(write_payload() == sizeof(payload) && read_waits == 1 && sends == 2);
  reset();
  send_results[0] = SEND_WANT_READ;
  read_result = -1;
  assert(write_payload() == -1 && read_waits == 1 && sends == 1);
#ifdef TEST_GNUTLS
  reset();
  send_results[0] = GNUTLS_E_INTERRUPTED;
  assert(write_payload() == sizeof(payload) && sends == 2 && waits == 0);
#endif

  reset();
  cancellation.cancelled = 1;
  assert(write_payload() == -1 && sends == 0);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  cancel_after_send = 1;
  assert(write_payload() == -1 && sends == 1 && waits == 0);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  wait_result = WAIT_OBJECT_0;
  assert(write_payload() == -1 && !active && sends == 1);
  assert(cancellation.acknowledged == 1 && enums == 0);

  reset();
  nonblocking_error = 1;
  assert(write_payload() == -1 && sends == 0);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  registration_error = 1;
  assert(write_payload() == -1 && !active && waits == 0);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  wait_result = WAIT_FAILED;
  assert(write_payload() == -1 && !active);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  enum_error = 1;
  assert(write_payload() == -1 && !active);
  reset();
  send_results[0] = GNUTLS_E_AGAIN;
  event_bits = FD_CLOSE;
  send_results[1] = -5;
  assert(write_payload() == -1 && !active && sends == 2);
  reset();
  send_results[0] = 0;
  assert(write_payload() == -1 && sends == 1 && waits == 0);
  reset();
  send_results[0] = -5;
  assert(write_payload() == -1 && sends == 1 && waits == 0);
#ifdef TEST_GNUTLS
  reset();
  data.rejected = 1;
  assert(write_payload() == -1 && sends == 0);
  data.rejected = 0;
#endif
  return 0;
}
