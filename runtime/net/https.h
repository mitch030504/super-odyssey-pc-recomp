// One blocking HTTPS request for small API calls (Nextendo's OAuth, game token and heartbeat; docs/NEXTENDO.md).
// HTTPS only, the certificate always checked against the operating system's trust store, and no way to turn that
// off. Linux and macOS use the system's curl; Windows uses WinHTTP. The response body is small (an API answer), so
// it is read into memory and refused above the caller's limit.
//
// Request headers and the body are handed to curl in its config on stdin, never on the command line: they carry
// tokens, and ps shows a process's arguments to every local user.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name, *value;
} HttpsHeader;

typedef struct {
    int status;        // HTTP status (0: no answer)
    char *body;        // malloc'd, NUL-terminated (NULL when there is none)
    size_t len;        // bytes in body, not counting the terminator
    int retry_after;   // Retry-After in seconds (0: none, or not a number)
} HttpsResponse;

// method: GET, POST, ... (an HTTP token). url: https:// only. hdrs: extra request headers. body/body_len: the request
// body (NULL/0: none). limit: the largest body accepted (0: no explicit limit). out: the answer, freed with
// https_response_free. why: a short reason when false. One log line per call, with the host and path but never the
// query string (it can carry an authorization code).
bool https_request(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                   size_t body_len, size_t limit, HttpsResponse *out, char *why, size_t cap);
void https_response_free(HttpsResponse *r);

// The curl `--config -` text for one request. header_file receives the response headers (curl -D). malloc'd and
// NUL-terminated; NULL (why set) when a value cannot be represented safely (a NUL in the body, a newline in a header
// name or value, a non-token method, a URL that is not https). Exposed for the unit test; https_request uses it.
char *https_curl_config(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                        size_t body_len, size_t limit, const char *header_file, char *why, size_t cap);

#ifdef __cplusplus
}
#endif
