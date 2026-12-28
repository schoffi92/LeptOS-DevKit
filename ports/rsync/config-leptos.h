/* config-leptos.h - rsync's config.h on LeptOS, for build-leptos.sh.
 * Made by ports/mk-leptos.sh: do not edit. */
/* config.h.  Generated from config.h.in by configure.  */
/* config.h.in.  Generated from configure.ac by autoheader.  */
/* Define if building universal (internal helper macro) */
/* Define to 1 if link() can hard-link special files. */
/* Define to 1 if link() can hard-link symlinks. */
/* Define to 1 if chown modifies symlinks. */
/* Undefine if you do not want locale features. By default this is defined. */
#define CONFIG_LOCALE 1
/* Define to one of `_getb67', `GETB67', `getb67' for Cray-2 and Cray-YMP
   systems. This function is required for `alloca.c' support on those systems.
   */
/* Define to 1 if using `alloca.c'. */
/* Define to 1 if using external zlib */
/* Used to make "checker" understand that FD_ZERO() clears memory. */
/* Flush gcov counters at exit_cleanup: rsync's children exit via _exit(),
   which bypasses the gcov atexit handler, so without this no .gcda is written
   for the receiver/generator/daemon-worker processes. */
/* Define to the type of elements in the array set by `getgroups'. Usually
   this is either `int' or `gid_t'. */
#define GETGROUPS_T gid_t
/* Define to 1 if the `getpgrp' function requires zero arguments. */
#define GETPGRP_VOID 1
/* Define to 1 if you have the `aclsort' function. */
/* Define to 1 if you have the `acl_delete_def_file_at' function. */
/* true if you have acl_get_perm_np */
/* Define to 1 if you have the <acl/libacl.h> header file. */
/* Define to 1 if you have the `acl_set_file_at' function. */
/* true if you have AIX ACLs */
/* Define to 1 if you have `alloca', as a function or macro. */
#define HAVE_ALLOCA 1
/* Define to 1 if you have <alloca.h> and it should be used (not on Ultrix).
   */
#define HAVE_ALLOCA_H 1
/* Define to 1 if you have the <arpa/inet.h> header file. */
#define HAVE_ARPA_INET_H 1
/* Define to 1 if you have the <arpa/nameser.h> header file. */
/* Define to 1 if you have the `asprintf' function. */
#define HAVE_ASPRINTF 1
/* Define to 1 if you have the `attropen' function. */
/* Define to 1 if you have the <attr/xattr.h> header file. */
/* Define to 1 if readdir() is broken */
/* Define to 1 if you have the <bsd/string.h> header file. */
/* Define to 1 if vsprintf has a C99-compatible return value */
/* Define to 1 if you have the `chflags' function. */
/* Define to 1 if you have the `chmod' function. */
#define HAVE_CHMOD 1
/* Define to 1 if you have the `chown' function. */
#define HAVE_CHOWN 1
/* Define to 1 if you have the <compat.h> header file. */
/* Define to 1 if you have the "connect" function */
#define HAVE_CONNECT 1
/* Define to 1 if you have the <ctype.h> header file. */
#define HAVE_CTYPE_H 1
/* Define to 1 if you have the <dirent.h> header file, and it defines `DIR'.
   */
#define HAVE_DIRENT_H 1
/* Define to 1 if you have a working dirfd() (function or macro). */
/* Define to 1 if you have the <dl.h> header file. */
/* Define if posix_fallocate is efficient (Cygwin) */
/* Define to 1 if errno is declared in errno.h */
#define HAVE_ERRNO_DECL 1
/* Define to 1 if you have the `extattr_get_link' function. */
/* Define to 1 if you have the fallocate function and it compiles and links
   without error */
/* Define if FALLOC_FL_PUNCH_HOLE is available. */
/* Define if FALLOC_FL_ZERO_RANGE is available. */
/* Define to 1 if you have the `fchmod' function. */
/* Define to 1 if you have the <fcntl.h> header file. */
#define HAVE_FCNTL_H 1
/* Define to 1 if you have the `fdopendir' function. */
/* Define to 1 if you have the <float.h> header file. */
#define HAVE_FLOAT_H 1
/* True if you have FreeBSD xattrs */
/* Define to 1 if you have the `fstat' function. */
#define HAVE_FSTAT 1
/* Define to 1 if you have the `ftruncate' function. */
#define HAVE_FTRUNCATE 1
/* Define to 1 if you have the `futimens' function. */
#define HAVE_FUTIMENS 1
/* Define to 1 if you have the "getaddrinfo" function and required types. */
#define HAVE_GETADDRINFO 1
/* Define to 1 if you have the `getattrlist' function. */
/* Define to 1 if you have the `getcwd' function. */
#define HAVE_GETCWD 1
/* Define to 1 if you have the `getegid' function. */
#define HAVE_GETEGID 1
/* Define to 1 if you have the `geteuid' function. */
#define HAVE_GETEUID 1
/* Define to 1 if you have the `getgrouplist' function. */
/* Define to 1 if you have the `getgroups' function. */
#define HAVE_GETGROUPS 1
/* Define to 1 if you have the `getpass' function. */
#define HAVE_GETPASS 1
/* Define to 1 if you have the `getpgrp' function. */
#define HAVE_GETPGRP 1
/* Define to 1 if you have the `getrlimit' function. */
/* Define to 1 if gettimeofday() takes a time-zone arg */
#define HAVE_GETTIMEOFDAY_TZ 1
/* Define to 1 if you have the `getxattr' function. */
/* Define to 1 if you have the <grp.h> header file. */
#define HAVE_GRP_H 1
/* true if you have HPUX ACLs */
/* Define to 1 if you have the <iconv.h> header file. */
#define HAVE_ICONV_H 1
/* Define to 1 if you have the `iconv_open' function. */
#define HAVE_ICONV_OPEN 1
/* Define to 1 if you have the <idn2.h> header file. */
/* Define to 1 if the system has the type `id_t'. */
#define HAVE_ID_T 1
/* Define to 1 if you have the `inet_ntop' function. */
#define HAVE_INET_NTOP 1
/* Define to 1 if you have the `inet_pton' function. */
#define HAVE_INET_PTON 1
/* Define to 1 if you have the `initgroups' function. */
/* Define to 1 if you have the `innetgr' function. */
/* Define to 1 if you have the <inttypes.h> header file. */
#define HAVE_INTTYPES_H 1
/* true if you have IRIX ACLs */
/* Define to 1 if you have the <langinfo.h> header file. */
#define HAVE_LANGINFO_H 1
/* Define to 1 if you have the `lchmod' function. */
/* Define to 1 if you have the `lchown' function. */
#define HAVE_LCHOWN 1
/* Define to 1 if you have the `acl' library (-lacl). */
/* Define to 1 if libacl provides
   acl_get_file_at/acl_set_file_at/acl_delete_def_file_at */
/* Define to 1 if you have the <libcharset.h> header file. */
/* Define to 1 if you have the `inet' library (-linet). */
/* Define to 1 if you have the `nsl' library (-lnsl). */
/* Define to 1 if you have the `nsl_s' library (-lnsl_s). */
/* Define to 1 if you have the `popt' library (-lpopt). */
/* Define to 1 if you have the `resolv' library (-lresolv). */
/* Define to 1 if you have the `sec' library (-lsec). */
/* Define to 1 if you have the `socket' library (-lsocket). */
/* Define to 1 if you have the `z' library (-lz). */
/* Define to 1 if you have the <limits.h> header file. */
#define HAVE_LIMITS_H 1
/* Define to 1 if you have the `link' function. */
#define HAVE_LINK 1
/* Define to 1 if you have the `linkat' function. */
/* Define to 1 if you have the <linux/falloc.h> header file. */
/* Define to 1 if you have the <linux/ioprio.h> header file. */
/* True if you have Linux xattrs (or equivalent) */
/* Define to 1 if you have the `locale_charset' function. */
/* Define to 1 if you have the <locale.h> header file. */
#define HAVE_LOCALE_H 1
/* Define to 1 if the type `long double' works and has more range or precision
   than `double'. */
#define HAVE_LONG_DOUBLE 1
/* Define to 1 if the type `long double' works and has more range or precision
   than `double'. */
#define HAVE_LONG_DOUBLE_WIDER 1
/* Define to 1 if you have the `lseek64' function. */
/* Define to 1 if you have the `lutimes' function. */
/* Define to 1 if you have the <lz4.h> header file. */
/* Define to 1 if you have the `mallinfo' function. */
#define HAVE_MALLINFO 1
/* Define to 1 if you have the `mallinfo2' function. */
/* Define to 1 if you have the <malloc.h> header file. */
#define HAVE_MALLOC_H 1
/* Define to 1 if you have the `mbrtowc' function. */
#define HAVE_MBRTOWC 1
/* Define to 1 if you have the <mcheck.h> header file. */
/* Define to 1 if you have the `memmove' function. */
#define HAVE_MEMMOVE 1
/* Define to 1 if you have the <memory.h> header file. */
#define HAVE_MEMORY_H 1
/* Define to 1 if you have the `mkfifo' function. */
#define HAVE_MKFIFO 1
/* Define to 1 if you have the `mkfifoat' function. */
/* Define to 1 if you have the `mknod' function. */
/* Define to 1 if you have the `mknodat' function. */
/* Define to 1 if you have the `mkstemp64' function. */
/* Define to 1 if you have the `mktime' function. */
#define HAVE_MKTIME 1
/* Define to 1 if the system has the type `mode_t'. */
#define HAVE_MODE_T 1
/* Define to 1 if you have the `mtrace' function. */
/* Define to 1 if you have the `nanosleep' function. */
#define HAVE_NANOSLEEP 1
/* Define to 1 if you have the <ndir.h> header file, and it defines `DIR'. */
/* Define to 1 if you have the <netdb.h> header file. */
#define HAVE_NETDB_H 1
/* Define to 1 if you have the <netgroup.h> header file. */
/* Define to 1 if you have the <netinet/in_systm.h> header file. */
/* Define to 1 if you have the <netinet/ip.h> header file. */
/* Define to 1 if you have the `nl_langinfo' function. */
#define HAVE_NL_LANGINFO 1
/* Define to 1 if the system has the type `off_t'. */
#define HAVE_OFF_T 1
/* Define to 1 if you have the `open64' function. */
/* Define to use Linux openat2(RESOLVE_BENEATH) in secure_relative_open where
   available. */
/* Define to 1 if you have the <openssl/md4.h> header file. */
/* Define to 1 if you have the <openssl/md5.h> header file. */
/* true if you have Mac OS X ACLs */
/* True if you have Mac OS X xattrs */
/* Define to 1 if the system has the type `pid_t'. */
#define HAVE_PID_T 1
/* Define to 1 if you have the `poll' function. */
#define HAVE_POLL 1
/* Define to 1 if you have the <poll.h> header file. */
#define HAVE_POLL_H 1
/* Define to 1 if you have the <popt.h> header file. */
/* Define to 1 if you have the <popt/popt.h> header file. */
/* true if you have posix ACLs */
/* Define to 1 if you have the `posix_fallocate' function. */
/* Define to 1 if you have the `putenv' function. */
#define HAVE_PUTENV 1
/* Define to 1 if you have the `readlink' function. */
#define HAVE_READLINK 1
/* Define to 1 if remote shell is remsh, not rsh */
/* Define to 1 if mkstemp() is available and works right */
/* Define to 1 if you have the `setattrlist' function. */
/* Define to 1 if you have the `setenv' function. */
#define HAVE_SETENV 1
/* Define to 1 if you have the `seteuid' function. */
#define HAVE_SETEUID 1
/* Define to 1 if you have the `setgroups' function. */
/* Define to 1 if you have the `setlocale' function. */
#define HAVE_SETLOCALE 1
/* Define to 1 if you have the `setmode' function. */
/* Define to 1 if you have the `setpriority' function. */
/* Define to 1 if you have the `setrlimit' function. */
/* Define to 1 if you have the `setsid' function. */
#define HAVE_SETSID 1
/* Define to 1 if you have the `setvbuf' function. */
#define HAVE_SETVBUF 1
/* Define to 1 if you have the `sigaction' function. */
#define HAVE_SIGACTION 1
/* Define to 1 if you have the `sigprocmask' function. */
#define HAVE_SIGPROCMASK 1
/* Define to 1 if the system has the type `size_t'. */
#define HAVE_SIZE_T 1
/* Define to 1 if you have the `snprintf' function. */
#define HAVE_SNPRINTF 1
/* Do we have sockaddr_in6.sin6_scope_id? */
#define HAVE_SOCKADDR_IN6_SCOPE_ID 1
/* Do we have sockaddr_in.sin_len? */
/* Do we have sockaddr.sa_len? */
/* Do we have sockaddr_un.sun_len? */
/* Define to 1 if you have the "socketpair" function */
/* true if you have solaris ACLs */
/* True if you have Solaris xattrs */
/* Define to 1 if you have the <stdint.h> header file. */
#define HAVE_STDINT_H 1
/* Define to 1 if you have the <stdlib.h> header file. */
#define HAVE_STDLIB_H 1
/* Define to 1 if you have the `stpcpy' function. */
#define HAVE_STPCPY 1
/* Define to 1 if you have the `strcasecmp' function. */
#define HAVE_STRCASECMP 1
/* Define to 1 if you have the `strchr' function. */
#define HAVE_STRCHR 1
/* Define to 1 if you have the `strerror' function. */
#define HAVE_STRERROR 1
/* Define to 1 if you have the `strftime' function. */
#define HAVE_STRFTIME 1
/* Define to 1 if you have the <strings.h> header file. */
#define HAVE_STRINGS_H 1
/* Define to 1 if you have the <string.h> header file. */
#define HAVE_STRING_H 1
/* Define to 1 if you have the `strlcat' function. */
#define HAVE_STRLCAT 1
/* Define to 1 if you have the `strlcpy' function. */
#define HAVE_STRLCPY 1
/* Define to 1 if you have the `strpbrk' function. */
#define HAVE_STRPBRK 1
/* Define to 1 if you have the `strtol' function. */
#define HAVE_STRTOL 1
/* Define to 1 if the system has the type `struct addrinfo'. */
#define HAVE_STRUCT_ADDRINFO 1
/* Define to 1 if the system has the type `struct sockaddr_storage'. */
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
/* Define to 1 if the system has the type `struct stat64'. */
/* Define to 1 if `st_mtimensec' is a member of `struct stat'. */
/* Define to 1 if `st_mtimespec.tv_nsec' is a member of `struct stat'. */
/* Define to 1 if `st_mtim.tv_nsec' is a member of `struct stat'. */
#define HAVE_STRUCT_STAT_ST_MTIM_TV_NSEC 1
/* Define to 1 if `st_rdev' is a member of `struct stat'. */
#define HAVE_STRUCT_STAT_ST_RDEV 1
/* Define to 1 if you have the "struct utimbuf" type */
#define HAVE_STRUCT_UTIMBUF 1
/* Define to 1 if you have the <sys/acl.h> header file. */
/* Define to 1 if you have the <sys/attr.h> header file. */
/* Define to 1 if you have the <sys/dir.h> header file, and it defines `DIR'.
   */
/* Define to 1 if you have the <sys/extattr.h> header file. */
/* Define to 1 if you have the SYS_fallocate syscall number */
/* Define to 1 if you have the <sys/fcntl.h> header file. */
#define HAVE_SYS_FCNTL_H 1
/* Define to 1 if you have the <sys/file.h> header file. */
#define HAVE_SYS_FILE_H 1
/* Define to 1 if you have the <sys/filio.h> header file. */
/* Define to 1 if you have the <sys/ioctl.h> header file. */
#define HAVE_SYS_IOCTL_H 1
/* Define to 1 if you have the <sys/mode.h> header file. */
/* Define to 1 if you have the <sys/ndir.h> header file, and it defines `DIR'.
   */
/* Define to 1 if you have the <sys/param.h> header file. */
#define HAVE_SYS_PARAM_H 1
/* Define to 1 if you have the <sys/resource.h> header file. */
#define HAVE_SYS_RESOURCE_H 1
/* Define to 1 if you have the <sys/select.h> header file. */
#define HAVE_SYS_SELECT_H 1
/* Define to 1 if you have the <sys/socket.h> header file. */
#define HAVE_SYS_SOCKET_H 1
/* Define to 1 if you have the <sys/stat.h> header file. */
#define HAVE_SYS_STAT_H 1
/* Define to 1 if you have the <sys/syscall.h> header file. */
/* Define to 1 if you have the <sys/time.h> header file. */
#define HAVE_SYS_TIME_H 1
/* Define to 1 if you have the <sys/types.h> header file. */
#define HAVE_SYS_TYPES_H 1
/* Define to 1 if you have the <sys/unistd.h> header file. */
#define HAVE_SYS_UNISTD_H 1
/* Define to 1 if you have the <sys/un.h> header file. */
/* Define to 1 if you have the <sys/wait.h> header file. */
#define HAVE_SYS_WAIT_H 1
/* Define to 1 if you have the <sys/xattr.h> header file. */
/* Define to 1 if you have the `tcgetpgrp' function. */
#define HAVE_TCGETPGRP 1
/* true if you have Tru64 ACLs */
/* Define to 1 if you have the <unistd.h> header file. */
#define HAVE_UNISTD_H 1
/* true if you have UnixWare ACLs */
/* Define to 1 if you have the `unsetenv' function. */
#define HAVE_UNSETENV 1
/* Define to 1 if you have the `usleep' function. */
#define HAVE_USLEEP 1
/* Define to 1 if you have the `utime' function. */
#define HAVE_UTIME 1
/* Define to 1 if you have the `utimensat' function. */
/* Define to 1 if you have the `utimes' function. */
#define HAVE_UTIMES 1
/* Define to 1 if you have the <utime.h> header file. */
#define HAVE_UTIME_H 1
/* Define to 1 if `utime(file, NULL)' sets file's timestamp to the present. */
#define HAVE_UTIME_NULL 1
/* Define to 1 if you have the `vasprintf' function. */
#define HAVE_VASPRINTF 1
/* Define to 1 if you have the `va_copy' function. */
/* Define to 1 if you have the `vsnprintf' function. */
#define HAVE_VSNPRINTF 1
/* Define to 1 if you have the `wait4' function. */
/* Define to 1 if you have the `waitpid' function. */
#define HAVE_WAITPID 1
/* Define to 1 if you have the <wchar.h> header file. */
#define HAVE_WCHAR_H 1
/* Define to 1 if the setxattrat/getxattrat/removexattrat syscalls are
   available */
/* Define to 1 if you have the <xxhash.h> header file. */
/* Define to 1 if you have the <zlib.h> header file. */
#define HAVE_ZLIB_H 1
/* Define to 1 if you have the <zstd.h> header file. */
/* Define to 1 if you have the `_acl' function. */
/* Define to 1 if you have the `_facl' function. */
/* Define to 1 if you have the `__acl' function. */
/* Define to 1 if you have the `__facl' function. */
/* Define to 1 if you have the `__va_copy' function. */
/* Define as const if the declaration of iconv() needs const. */
#define ICONV_CONST 
/* Define if you want the --iconv option. Specifying a value will set the
   default iconv setting (a NULL means no --iconv processing by default). */
#define ICONV_OPTION NULL
/* true if you have IPv6 */
/* Define to 1 if `major', `minor', and `makedev' are declared in <mkdev.h>.
   */
/* Define to 1 if `major', `minor', and `makedev' are declared in
   <sysmacros.h>. */
/* Define to 1 if makedev() takes 3 args */
/* unprivileged group for unprivileged user */
#define NOBODY_GROUP "nogroup"
/* unprivileged user--e.g. nobody */
#define NOBODY_USER "nobody"
/* True if device files do not support xattrs */
/* True if special files do not support xattrs */
/* True if symlinks do not support user xattrs */
/* True if symlinks do not support xattrs */
/* package name for rsync */
#define PACKAGE "rsync"
/* Define to the address where bug reports for this package should be sent. */
#define PACKAGE_BUGREPORT "https://rsync.samba.org/bug-tracking.html"
/* Define to the full name of this package. */
#define PACKAGE_NAME "rsync"
/* Define to the full name and version of this package. */
#define PACKAGE_STRING "rsync  "
/* Define to the one symbol short name of this package. */
#define PACKAGE_TARNAME "rsync"
/* Define to the home page for this package. */
#define PACKAGE_URL ""
/* Define to the version of this package. */
#define PACKAGE_VERSION " "
/* sysconfig dir for popt */
#define POPT_SYSCONFDIR "/etc"
/* location of configuration file for rsync server */
#define RSYNCD_SYSCONF "/etc/rsyncd.conf"
/* location of rsync on remote machine */
#define RSYNC_PATH "rsync"
/* default -e command */
#define RSYNC_RSH "/apps/dropbear/bin/dbclient"
/* Define to 1 if --secluded-args should be the default */
/* Define to 1 if sockets need to be shutdown */
/* Define to 1 if "signed char" is a valid type */
#define SIGNED_CHAR_OK 1
/* The size of `char*', as computed by sizeof. */
#define SIZEOF_CHARP 8
/* The size of `int', as computed by sizeof. */
#define SIZEOF_INT 4
/* The size of `int16_t', as computed by sizeof. */
#define SIZEOF_INT16_T 2
/* The size of `int32_t', as computed by sizeof. */
#define SIZEOF_INT32_T 4
/* The size of `int64_t', as computed by sizeof. */
#define SIZEOF_INT64_T 8
/* The size of `long', as computed by sizeof. */
#define SIZEOF_LONG 8
/* The size of `long long', as computed by sizeof. */
#define SIZEOF_LONG_LONG 8
/* The size of `off64_t', as computed by sizeof. */
#define SIZEOF_OFF64_T 0
/* The size of `off_t', as computed by sizeof. */
#define SIZEOF_OFF_T 8
/* The size of `short', as computed by sizeof. */
#define SIZEOF_SHORT 2
/* The size of `time_t', as computed by sizeof. */
#define SIZEOF_TIME_T 8
/* The size of `uint16_t', as computed by sizeof. */
#define SIZEOF_UINT16_T 2
/* The size of `uint32_t', as computed by sizeof. */
#define SIZEOF_UINT32_T 4
/* If using the C implementation of alloca, define if you know the
   direction of stack growth for your system; otherwise it will be
   automatically deduced at runtime.
	STACK_DIRECTION > 0 => grows toward higher addresses
	STACK_DIRECTION < 0 => grows toward lower addresses
	STACK_DIRECTION = 0 => direction of growth unknown */
/* Define to 1 if you have the ANSI C header files. */
#define STDC_HEADERS 1
/* Define to 1 to add support for ACLs */
/* Define to 1 to do POSIX ACL ops via fd/at xattr syscalls (lib/acl.c) */
/* Undefine if you do not want IDN support. By default this is defined. */
/* Undefine if you do not want LZ4 compression. By default this is defined. */
/* Define to 1 to add support for extended attributes */
/* Undefine if you do not want xxhash checksums. By default this is defined.
   */
/* Undefine if you do not want zstd compression. By default this is defined.
   */
/* Define to 1 if you want rsync to make use of iconv_open() */
#define USE_ICONV_OPEN 1
/* Define to 1 to enable MD5 ASM optimizations */
/* Undefine if you do not want to use openssl crypto library. By default this
   is defined. */
/* Define to 1 to enable rolling-checksum ASM optimizations (requires
   --enable-roll-simd) */
/* Define to 1 to enable rolling-checksum SIMD optimizations */
/* String to pass to iconv() for the UTF-8 charset. */
#define UTF8_CHARSET "UTF-8"
/* Define WORDS_BIGENDIAN to 1 if your processor stores words with the most
   significant byte first (like Motorola and SPARC, unlike Intel). */
#if defined AC_APPLE_UNIVERSAL_BUILD
# if defined __BIG_ENDIAN__
#  define WORDS_BIGENDIAN 1
# endif
#else
# ifndef WORDS_BIGENDIAN
/* #  undef WORDS_BIGENDIAN */
# endif
#endif
/* Enable large inode numbers on Mac OS X 10.5.  */
#ifndef _DARWIN_USE_64_BIT_INODE
# define _DARWIN_USE_64_BIT_INODE 1
#endif
/* Number of bits in a file offset, on hosts where this is settable. */
/* Define _GNU_SOURCE so that we get all necessary prototypes */
#define _GNU_SOURCE 1
/* Define for large files, on AIX-style hosts. */
/* Define to `int' if <sys/types.h> doesn't define. */
/* Define to `__inline__' or `__inline' if that's what the C compiler
   calls it, or to nothing if 'inline' is not supported under any name.  */
#ifndef __cplusplus
#endif
/* Define to `unsigned int' if <sys/types.h> does not define. */
/* type to use in place of socklen_t if not defined */
/* Define to `int' if <sys/types.h> doesn't define. */
