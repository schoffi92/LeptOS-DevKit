#pragma once

/*
 * tls - TLS (the "S" of https) over a connected TCP socket, for POSIX
 * programs. A thin layer over Mbed TLS:
 *
 *   int fd = socket(...); connect(fd, ...);
 *   struct tls *t = tls_connect(fd, "example.com", err, sizeof err);
 *   tls_write(t, request, n);
 *   while ((n = tls_read(t, buf, sizeof buf)) > 0) ...
 *   tls_close(t);  close(fd);
 *
 * The server's certificate must be valid, for that host name, and signed
 * (through any intermediates) by one of the authorities in TLS_CA_FILE
 * (Mozilla's list). Otherwise tls_connect fails and says why -- there is
 * no "insecure" switch here; a program that wants one must ask for it with
 * TLS_INSECURE, and should say loudly that it did.
 *
 * TLS 1.2 and 1.3. The socket stays the caller's: tls_close does not
 * close it. Its receive timeout (SO_RCVTIMEO) applies to the handshake
 * and to every read.
 */

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TLS_CA_FILE "/etc/ssl/certs/ca-certificates.crt"

#define TLS_INSECURE 1          /* tls_connect_ex: do not check the certificate */

struct tls;

struct tls *tls_connect(int fd, const char *host, char *err, size_t errlen);
struct tls *tls_connect_ex(int fd, const char *host, int flags, char *err, size_t errlen);
ssize_t tls_read(struct tls *t, void *buf, size_t len);   /* 0: the end; -1: errno */
ssize_t tls_write(struct tls *t, const void *buf, size_t len);    /* all of it, or -1 */
void    tls_close(struct tls *t);   /* says goodbye (close_notify), frees; not the socket */

/* For curl -v and the like: "TLSv1.3", "TLS1-3-AES-128-GCM-SHA256", and the
   certificate's subject ("CN=example.com, ..."). */
const char *tls_version(struct tls *t);
const char *tls_cipher(struct tls *t);
int tls_peer_subject(struct tls *t, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
