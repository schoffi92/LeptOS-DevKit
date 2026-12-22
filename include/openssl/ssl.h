/*
 * openssl/ssl.h - a small OpenSSL-compatible TLS client API over Mbed TLS.
 *
 * Programs written for OpenSSL (Links first, later others) compile against
 * these headers unchanged and get Mbed TLS underneath (lib/ossl/ossl.c). It
 * is a subset, not OpenSSL: a TLS 1.2/1.3 client on a socket, the CA store,
 * the peer's certificates and the host-name check. No server side, no
 * client certificates, no session reuse, no BIO chains (a BIO is only a
 * memory buffer to read PEM from), no EVP. A name missing here is a feature
 * missing there.
 *
 * What it keeps of OpenSSL's behaviour, because programs depend on it:
 *   - Non-blocking sockets: SSL_connect/SSL_read/SSL_write return -1 and
 *     SSL_get_error says SSL_ERROR_WANT_READ or _WANT_WRITE; call again with
 *     the same arguments when select/poll says the socket is ready.
 *   - A bad certificate does not stop the handshake (OpenSSL's default,
 *     SSL_VERIFY_NONE): it finishes, SSL_get_verify_result tells, and the
 *     program decides. The host name is checked separately, by
 *     X509_check_host -- as in OpenSSL, the verify result does not cover it.
 *
 * All of the API lives in this one header; the other openssl/ headers just
 * include it.
 */

#ifndef LEPTOS_OPENSSL_SSL_H
#define LEPTOS_OPENSSL_SSL_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* It is not OpenSSL, but it offers the 3.0 API for what it has. */
#define OPENSSL_VERSION_NUMBER  0x30000000L
#define OPENSSL_VERSION         0
#define SSLEAY_VERSION          OPENSSL_VERSION
const char *OpenSSL_version(int type);       /* "Mbed TLS 4.x.y (OpenSSL API subset)" */
#define SSLeay_version          OpenSSL_version

/* No FILE-based calls (ERR_print_errors_fp, SSL_use_certificate_file ...). */
#define OPENSSL_NO_STDIO
#define OPENSSL_NO_SSL3
#define OPENSSL_NO_COMP

#define OPENSSL_malloc(n)       malloc(n)
#define OPENSSL_free(p)         free(p)

typedef struct ssl_ctx_st     SSL_CTX;
typedef struct ssl_st         SSL;
typedef struct ssl_method_st  SSL_METHOD;
typedef struct x509_st        X509;
typedef struct x509_store_st  X509_STORE;
typedef struct bio_st         BIO;
typedef struct mbedtls_asn1_named_data X509_NAME;   /* Mbed TLS's own, opaque here */

typedef int pem_password_cb(char *buf, int size, int rwflag, void *userdata);

/* ---- start-up ---------------------------------------------------------------- */

int  OPENSSL_init_ssl(uint64_t opts, const void *settings);   /* 1 */
#define SSL_library_init()            OPENSSL_init_ssl(0, NULL)
#define OpenSSL_add_ssl_algorithms()  OPENSSL_init_ssl(0, NULL)
#define SSLeay_add_ssl_algorithms()   OPENSSL_init_ssl(0, NULL)
#define SSL_load_error_strings()      ((void)0)

const SSL_METHOD *TLS_client_method(void);
#define SSLv23_client_method   TLS_client_method
#define TLS_method             TLS_client_method
#define SSLv23_method          TLS_client_method

/* ---- protocol versions and options ---------------------------------------------- */

#define TLS1_2_VERSION  0x0303
#define TLS1_3_VERSION  0x0304
/* Mbed TLS speaks only TLS 1.2 and 1.3. So there is no SSL3_VERSION,
   TLS1_VERSION or TLS1_1_VERSION, and no SSL_OP_NO_TLSv1_2 (with 1.2 off
   only 1.3 would remain, which no fallback wants): programs that #ifdef
   these skip the steps that cannot happen here. */

#define SSL_OP_ALL              0L
#define SSL_OP_NO_COMPRESSION   0L         /* there is none */
#define SSL_OP_NO_SSLv2         0L         /* neither exists */
#define SSL_OP_NO_SSLv3         0L
#define SSL_OP_NO_TICKET        0L
#define SSL_OP_NO_TLSv1_3       (1L << 29)

#define SSL_MODE_ENABLE_PARTIAL_WRITE        1L   /* always so */
#define SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER  2L   /* always so */
#define SSL_MODE_AUTO_RETRY                  4L

long SSL_CTX_set_options(SSL_CTX *ctx, long op);
long SSL_set_options(SSL *s, long op);
long SSL_CTX_set_mode(SSL_CTX *ctx, long mode);
long SSL_set_mode(SSL *s, long mode);
int  SSL_CTX_set_min_proto_version_fn(SSL_CTX *ctx, int version);
int  SSL_CTX_set_max_proto_version_fn(SSL_CTX *ctx, int version);
/* Macros in OpenSSL, and programs test for them with #ifdef. */
#define SSL_CTX_set_min_proto_version(ctx, v)  SSL_CTX_set_min_proto_version_fn(ctx, v)
#define SSL_CTX_set_max_proto_version(ctx, v)  SSL_CTX_set_max_proto_version_fn(ctx, v)

/* ---- the context: settings and trusted authorities, shared by connections ---- */

SSL_CTX *SSL_CTX_new(const SSL_METHOD *method);
void SSL_CTX_free(SSL_CTX *ctx);
/* The system's authorities: /etc/ssl/certs/ca-certificates.crt. 1 or 0. */
int  SSL_CTX_set_default_verify_paths(SSL_CTX *ctx);
/* A PEM file of authorities (path: not supported, must be NULL). 1 or 0. */
int  SSL_CTX_load_verify_locations(SSL_CTX *ctx, const char *file, const char *path);
X509_STORE *SSL_CTX_get_cert_store(const SSL_CTX *ctx);
void SSL_CTX_set_default_passwd_cb(SSL_CTX *ctx, pem_password_cb *cb);   /* kept, unused */

#define SSL_VERIFY_NONE  0
#define SSL_VERIFY_PEER  1
/* SSL_VERIFY_PEER: a bad certificate fails the handshake; NONE (the
   default): it finishes and SSL_get_verify_result tells. */
void SSL_CTX_set_verify(SSL_CTX *ctx, int mode, int (*callback)(int, void *));  /* callback: unused */

/* ---- a connection ------------------------------------------------------------------- */

SSL *SSL_new(SSL_CTX *ctx);
void SSL_free(SSL *s);               /* frees; does not close the socket */
int  SSL_set_fd(SSL *s, int fd);     /* 1 */
/* The name sent to the server (SNI) and, unless it is NULL, the name
   Mbed TLS itself would check; we leave checking to X509_check_host. */
#define SSL_CTRL_SET_TLSEXT_HOSTNAME  55
int  SSL_set_tlsext_host_name(SSL *s, const char *name);   /* 1 or 0 */

int  SSL_connect(SSL *s);   /* 1 done; -1: see SSL_get_error */
int  SSL_read(SSL *s, void *buf, int num);         /* > 0 bytes; 0 the end; -1 */
int  SSL_write(SSL *s, const void *buf, int num);  /* > 0 bytes (maybe fewer); -1 */
int  SSL_pending(const SSL *s);                    /* decrypted bytes waiting */
int  SSL_shutdown(SSL *s);                         /* sends close_notify; 1 */
void SSL_set_quiet_shutdown(SSL *s, int mode);     /* 1: SSL_shutdown sends nothing */

#define SSL_ERROR_NONE         0
#define SSL_ERROR_SSL          1   /* a TLS failure; ERR_get_error says which */
#define SSL_ERROR_WANT_READ    2
#define SSL_ERROR_WANT_WRITE   3
#define SSL_ERROR_SYSCALL      5   /* the socket failed (errno), or closed early (errno 0) */
#define SSL_ERROR_ZERO_RETURN  6   /* the other side said goodbye */
int  SSL_get_error(const SSL *s, int ret);

/* After the handshake. */
const char *SSL_get_version(const SSL *s);       /* "TLSv1.3" */
const char *SSL_get_cipher_name(const SSL *s);   /* Mbed TLS's name: "TLS1-3-AES-128-GCM-SHA256" */
#define SSL_get_cipher  SSL_get_cipher_name
int  SSL_get_cipher_bits(const SSL *s, int *alg_bits);   /* key size: 128, 256 */
int  SSL_session_reused(const SSL *s);           /* 0: no session reuse */

/* ---- certificates ------------------------------------------------------------------- */

#define X509_V_OK                                      0
#define X509_V_ERR_UNSPECIFIED                         1
#define X509_V_ERR_CERT_NOT_YET_VALID                  9
#define X509_V_ERR_CERT_HAS_EXPIRED                   10
#define X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT        18
#define X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY  20
#define X509_V_ERR_CERT_REVOKED                       23
#define X509_V_ERR_INVALID_PURPOSE                    26
#define X509_V_ERR_CERT_UNTRUSTED                     27
long SSL_get_verify_result(const SSL *s);              /* X509_V_OK or why not */
const char *X509_verify_cert_error_string(long n);

/* The server's certificate: a new reference, X509_free it. */
X509 *SSL_get1_peer_certificate(const SSL *s);
#define SSL_get_peer_certificate  SSL_get1_peer_certificate

/* The chain the server sent, its certificate first. Belongs to the SSL. */
#define STACK_OF(type)  struct stack_st_##type
STACK_OF(X509);
STACK_OF(X509) *SSL_get_peer_cert_chain(const SSL *s);
STACK_OF(X509) *SSL_get0_verified_chain(const SSL *s);   /* the same here */
int   sk_X509_num(const STACK_OF(X509) *sk);
X509 *sk_X509_value(const STACK_OF(X509) *sk, int i);

void X509_free(X509 *x);
/* 1: the certificate is for this name (its DNS names, or its common name
   if it has none; "*.example.com" covers one label); 0: not. flags and
   peername are ignored (peername is set to NULL). */
int  X509_check_host(X509 *x, const char *name, size_t namelen, unsigned int flags, char **peername);
/* 1: the certificate is for this IP address (4 or 16 bytes); 0: not. */
int  X509_check_ip(X509 *x, const unsigned char *addr, size_t addrlen, unsigned int flags);

X509_NAME *X509_get_subject_name(const X509 *x);
X509_NAME *X509_get_issuer_name(const X509 *x);
/* "/C=US/O=Let's Encrypt/CN=R11". buf NULL: malloc'd (OPENSSL_free it). */
char *X509_NAME_oneline(const X509_NAME *name, char *buf, int size);

/* 1 or 0. The store keeps its own copy. */
int  X509_STORE_add_cert(X509_STORE *store, X509 *x);

/* ---- memory BIOs and PEM ------------------------------------------------------------ */

BIO *BIO_new_mem_buf(const void *buf, int len);   /* len -1: up to the NUL; not copied */
int  BIO_free(BIO *b);
/* The next certificate in the BIO (each call reads one); NULL at the end. */
X509 *PEM_read_bio_X509(BIO *bp, X509 **x, pem_password_cb *cb, void *u);

/* ---- errors ------------------------------------------------------------------------- */

/* The last TLS failure (an Mbed TLS error code, made positive); 0: none.
   get takes it away, peek leaves it. */
unsigned long ERR_get_error(void);
unsigned long ERR_peek_error(void);
void ERR_clear_error(void);
void ERR_error_string_n(unsigned long e, char *buf, size_t len);
char *ERR_error_string(unsigned long e, char *buf);   /* buf: 256 bytes, or NULL (static) */

/* Entropy comes from the kernel; these are here so seeding code compiles. */
void RAND_add(const void *buf, int num, double randomness);
int  RAND_status(void);                                   /* 1 */
int  RAND_bytes(unsigned char *buf, int num);             /* 1 or 0 */

#ifdef __cplusplus
}
#endif

#endif
