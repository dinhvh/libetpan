#ifndef MAILSTREAM_TLS_APPLE_H
#define MAILSTREAM_TLS_APPLE_H
#include <libetpan/mailstream_tls.h>
#ifdef __APPLE__
#include <Security/Security.h>
#ifdef __cplusplus
extern "C" {
#endif
/* CFNetwork results only. Independently owned presentation/re-evaluation object;
 * reconstructed from captured DER/policy, not the original live trust object
 * or its stapled evidence. Release with CFRelease(). Mutating/re-evaluating this
 * copy never changes a connection's verdict or authorizes a retry. */
LIBETPAN_EXPORT
int mailstream_tls_result_copy_sec_trust(
    const mailstream_tls_result *, SecTrustRef *);

#ifdef __cplusplus
}
#endif
#endif
#endif
