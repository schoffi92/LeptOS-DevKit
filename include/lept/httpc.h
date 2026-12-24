#pragma once

/*
 * httpc - a small HTTP/1.1 client over BSD sockets, for POSIX programs
 * (wget, curl).
 *
 * One request at a time, one connection each ("Connection: close"). It
 * follows redirects if asked, and undoes "chunked" transfer encoding: the
 * body the sink sees is always the real one. http:// and https:// (TLS: lib/tls.c).
 * TLS, which LeptOS does not have yet.
 *
 *   struct http_request rq = { .url = "http://example.com/", .follow = 1 };
 *   struct http_response rs;
 *   char err[128];
 *   int e = http_fetch(&rq, &rs, &callbacks, err, sizeof err);
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum http_error {
    HTTP_OK = 0,
    HTTP_E_URL,             /* not a URL we understand */
    HTTP_E_SCHEME,          /* neither http:// nor https:// */
    HTTP_E_RESOLVE,         /* the host name was not found */
    HTTP_E_CONNECT,         /* could not connect (refused, unreachable) */
    HTTP_E_TIMEOUT,         /* no answer in time */
    HTTP_E_PROTOCOL,        /* the server's answer made no sense */
    HTTP_E_REDIRECTS,       /* too many redirects */
    HTTP_E_WRITE,           /* the sink refused (a write failed) */
    HTTP_E_NETWORK,         /* the connection broke off, or no network */
    HTTP_E_TLS,             /* https: the handshake failed, or the certificate is not trusted */
};

#define HTTP_URL_MAX    1024

struct http_request {
    const char  *method;            /* NULL: GET (POST if there is a body) */
    const char  *url;
    const char *const *headers;     /* extra "Name: value" lines, NULL-terminated, or NULL */
    const void  *body;              /* sent as is; with Content-Length */
    size_t       body_len;
    const char  *user_agent;        /* NULL: "LeptOS-httpc/1.0" */
    int          follow;            /* follow redirects (3xx with a Location) */
    int          max_redirects;     /* 0: 20 */
    int          timeout_s;         /* for each wait on the server; 0: 30 */
    int          insecure;          /* https: accept any certificate (curl -k). Dangerous. */
};

struct http_response {
    int       status;                   /* 200, 404, ... */
    char      reason[64];               /* "OK" */
    long long content_length;           /* -1: not said */
    char      content_type[128];
    char      url[HTTP_URL_MAX];        /* where the answer came from, after redirects */
    char      location[HTTP_URL_MAX];   /* a redirect's target, if any */
    int       redirects;                /* how many were followed */
};

struct http_callbacks {
    void *ctx;
    /* The request as sent (headers only), for curl -v. May be NULL. */
    void (*sent)(void *ctx, const char *head, size_t len);
    /* Each response's header block, status line first, for -i / -v / -S.
       Called for redirects too. May be NULL. */
    void (*head)(void *ctx, const char *head, size_t len);
    /* After the headers of the final response, before the body; return
       nonzero to skip the body (curl -f on an error status). May be NULL. */
    int  (*start)(void *ctx, const struct http_response *rs);
    /* Body bytes. Return nonzero to stop (HTTP_E_WRITE). */
    int  (*body)(void *ctx, const void *data, size_t len);
    /* Now and then: bytes so far, and the total (-1 if unknown). May be NULL. */
    void (*progress)(void *ctx, long long got, long long total);
    /* https: after the handshake -- "TLSv1.3", the cipher suite, and the
       certificate's subject ("CN=example.com"). */
    void (*tls)(void *ctx, const char *version, const char *cipher, const char *subject);
};

/* Do the request. HTTP_OK if an answer came -- whatever its status (404 is
   an answer too). Otherwise an error, with a message in err. */
int http_fetch(const struct http_request *rq, struct http_response *rs,
               const struct http_callbacks *cb, char *err, size_t errlen);

/* 1 for an https:// URL. */
int http_url_is_https(const char *url);

/* The pieces of an http:// or https:// URL (port 80 or 443 if not given).
   Returns HTTP_OK, HTTP_E_URL or HTTP_E_SCHEME. */
int http_parse_url(const char *url, char *host, size_t hostlen, unsigned *port,
                   char *path, size_t pathlen);

#ifdef __cplusplus
}
#endif
