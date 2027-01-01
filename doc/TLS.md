# TLS verification and migration

The options-taking TLS API is additive. Existing applications retain their old
behavior until they opt in. The existing `mailstream_ssl_set_backend()` selection
also selects the verifier; there is no second backend selector. Backend selection
and the global default are startup configuration, before threads open streams.

## Strict connections

```c
mailstream *stream = NULL;
mailstream_tls_result *result = NULL;
int status = mailstream_ssl_connect_with_options(
    "mail.example", 993, 30, NULL, &stream, &result);
if (status == MAILSTREAM_TLS_OK) {
    /* NULL options means strict chain, server purpose and identity checks. */
    /* Use stream, then mailstream_close(stream). */
} else {
    /* stream is NULL. Inspect result; do not send credentials. */
}
mailstream_tls_result_free(result);
```

New options have the same strict defaults as NULL. Host connects derive identity
from the destination; descriptor opens require `set_peer_name()`. Identity and
SNI are independent: `set_server_name()` changes SNI only. Use ASCII DNS names
(IDNA conversion belongs to the caller), or unbracketed IP literals. Names and
DER inputs are copied. Private key bytes are erased when options are freed.
Options may be reused sequentially but must not be mutated during an operation.

IMAP, POP3, SMTP and NNTP have `*_ssl_connect_with_options()` wrappers. IMAP,
POP3 and SMTP also have `*_socket_starttls_with_options()`. These return protocol
status codes; inspect the separately owned TLS result for certificate failures.
A result can be NULL when the protocol refuses STARTTLS before TLS begins.
SMTP callers still perform EHLO before STARTTLS and again after a successful
upgrade. NNTP does not acquire a STARTTLS implementation through this change.

STARTTLS retains the original hostname/port from library socket connects, so
NULL options can derive identity. For externally supplied descriptors provide
identity explicitly. After the server accepts STARTTLS, any TLS failure closes
and clears the stream. The common stream upgrade API must only be called after
the protocol's successful STARTTLS response. It rejects buffered plaintext.
A failed protocol negotiation retains the protocol's existing error behavior.

The timeout-taking replacement for `mailstream_ssl_connect_timeout()` is
`mailstream_ssl_connect_with_options()`. Descriptor opens and upgrades also take
a timeout. Units are seconds; zero uses `mailstream_network_delay`. These retain
the existing transport timeout model, not a single wall-clock deadline spanning
DNS, TCP, every handshake wait and native trust evaluation. DNS and native trust
evaluation may not be interruptible. Identifiable handshake timeouts are reported
as `MAILSTREAM_TLS_ERROR_TIMEOUT`; transport setup failures remain CONNECTION.
Descriptor opens take ownership only on success; on failure the caller closes
its descriptor. Handshaking may change its nonblocking setting.

## Diagnostics and certificate presentation

Results survive stream cleanup, including certificate rejection. A chain copy is
a `carray` of owned `MMAPString *` values containing binary DER, leaf first.
Free it using `mailstream_certificate_chain_free()`, not `carray_free()` alone.
The chain may be incomplete; absence of evidence is represented by an empty
array. Early handshake failures do not necessarily provide any certificates.
CFNetwork may supply a built chain including locally discovered certificates.

`mailstream_tls_result_copy_sec_trust()` is an Apple presentation helper for
CFNetwork results. It constructs an independent `SecTrustRef` from the captured
certificates and policy. Release it with `CFRelease`. It does not retain the live
connection's original trust object or its stapled OCSP/SCT evidence. Re-evaluating
or editing this copy cannot change the result or authorize a connection. Other
backends return UNSUPPORTED for this helper. Certificate bytes remain portable.

`mailstream_tls_copy_peer()` and `mailstream_tls_evaluate()` support independent
evaluation. They do not themselves authorize or suspend a connection. A caller
using application-managed mode must gate authentication and application traffic.
That explicit mode returns NOT_EVALUATED, never TRUSTED.

## User approval and exceptions

On rejection, close the attempt (the new API already does), present its owned
result, and ask the user. Following an explicit approval:

```c
mailstream_tls_exception *approval = NULL;
unsigned int failures = mailstream_tls_result_get_failures(result);
int status = mailstream_tls_exception_create(result, failures, &approval);
if (status == MAILSTREAM_TLS_OK) {
    mailstream_tls_options_set_exception(options, approval);
    mailstream_tls_exception_free(approval); /* options retains it */
    /* Retry with the same endpoint, identity, SNI, anchors and policy. */
}
```

Supply exactly the reported failure mask, after deciding those failures are
acceptable. The retry binds the exact leaf certificate, logical destination
host/port, reference identity, backend and policy. Descriptor callers must set
endpoint context. Changes or additional failures reject the approval. Option
copies share a single atomic consumption state: one attempt consumes it even
when the transport subsequently fails. This is in-memory approval, with no
system trust changes, persistence, resumption or early application data.
Use a new user decision for another attempt. Acceptance relying on approval is
ACCEPTED_BY_EXCEPTION and retains the original failure diagnostics.

OpenSSL supports classified trust, identity and validity exceptions only when
its evaluation reaches completion without other failures. GnuTLS currently
supports identity-only exceptions after a separate clean chain/purpose check.
Apple's aggregate failure reporting does not establish the complete portable
failure set, so exception creation returns UNSUPPORTED there. OTHER failures
are never overridable. Unsupported approval must not trigger an automatic
fallback to application-managed mode.

## Legacy opt-in and compatibility

```c
/* Configure once at startup, before creating connections. */
mailstream_tls_set_default_mode(MAILSTREAM_TLS_DEFAULT_SECURE);
```

This makes legacy connections verify chain and expected identity after callback
configuration. Legacy hostname connects supply identity, and protocol STARTTLS
uses the retained original destination when no explicit name is given. Direct
legacy descriptor callers must provide a name through the existing server-name
entry point or callback setter; missing identity fails closed. Callbacks still
configure the native context, but disabling native verification cannot bypass
the independent gate. Native trust-store customization should migrate to the
portable anchor API; the gate does not import arbitrary native callback policy.
The legacy CA-file/path setter is recognized on OpenSSL and, in secure mode,
GnuTLS. Apple file/path trust configuration is unsupported.

The initial global mode is LEGACY. It preserves legacy verification behavior and
return shapes; it does not provide failed-connection results. Deprecation comments
recommend the new API without compiler warnings or removing exported symbols.
Explicit options override the global default, including intentionally opting
into application-managed verification.

## Backend capabilities and validation

Strict socket verification requires OpenSSL 1.1.1 or later (and renegotiation
control), or GnuTLS 3.6 or later. Older builds return UNSUPPORTED for strict
verification. The CFNetwork adapter uses Security.framework trust policies,
with older trust-evaluation fallbacks. Strict CFNetwork connections keep native
verification enabled, including subsequent handshakes. They support platform
roots and matching identity/SNI; custom live trust sources, a different or
explicitly disabled SNI, descriptor wrapping and portable DER client credentials
return UNSUPPORTED. Standalone Apple trust evaluation and the presentation helper
can use custom anchors. Trust roots are backend
specific; OpenSSL defaults do not automatically import Windows ROOT or Android
system certificate directories. Applications migrating from MailCore must
preserve their platform-root loading policy by supplying custom anchors.

Gated OpenSSL connections disable renegotiation; gated GnuTLS connections reject
rehandshake requests and further I/O. No cross-connection TLS session cache is
used by the new API.

Run `make -C unittest check` for deterministic tests, including policy ownership,
exception binding and Windows write mocks. Run
`python3 tests/tls-policy-test.py tests/tls-policy-client` after building for local
certificate/protocol fixtures; unavailable backends are skipped. Tests generate
short-lived local CA/server material and require loopback sockets and OpenSSL CLI.
Native macOS/iOS, Windows, Android and minimum-version builds require their own
platform CI; a passing Linux build does not establish those results.

Credit: @5aranx raised the server-name verification issue in
https://github.com/dinhvh/libetpan/pull/474.
