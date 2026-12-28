/* config-leptos.h - dropbear's config.h on LeptOS, for build-leptos.sh.
 * Made by ports/mk-leptos.sh: do not edit. */
/* config.h.  Generated from config.h.in by configure.  */
/* src/config.h.in.  Generated from configure.ac by autoheader.  */
/* Using AIX */
/* Broken getaddrinfo */
/* Use bundled libtom */
#define BUNDLED_LIBTOM 1
/* lastlog file location */
#define CONF_LASTLOG_FILE "/var/log/lastlog"
/* utmpx file location */
/* utmp file location */
/* wtmpx file location */
/* wtmp file location */
#define CONF_WTMP_FILE "/var/log/wtmp"
/* Disable use of lastlog() */
#define DISABLE_LASTLOG 1
/* Use PAM */
#define DISABLE_PAM 1
/* Disable use of pututline() */
#define DISABLE_PUTUTLINE 1
/* Disable use of pututxline() */
#define DISABLE_PUTUTXLINE 1
/* Using syslog */
#define DISABLE_SYSLOG 1
/* Disable use of utmp */
#define DISABLE_UTMP 1
/* Disable use of utmpx */
#define DISABLE_UTMPX 1
/* Disable use of wtmp */
#define DISABLE_WTMP 1
/* Disable use of wtmpx */
#define DISABLE_WTMPX 1
/* Use zlib */
#define DISABLE_ZLIB 1
/* Fuzzing */
#define DROPBEAR_FUZZ 0
/* Define to 1 if you have the 'basename' function. */
/* Define to 1 if you have the 'clearenv' function. */
/* Define to 1 if you have the 'clock_gettime' function. */
#define HAVE_CLOCK_GETTIME 1
/* Define if gai_strerror() returns const char * */
#define HAVE_CONST_GAI_STRERROR_PROTO 1
/* crypt() function */
/* Define to 1 if you have the <crypt.h> header file. */
/* Define to 1 if you have the 'daemon' function. */
/* htole64 is a macro */
#define HAVE_DECL_HTOLE64 1
/* Use /dev/ptc & /dev/pts */
/* Define to 1 if you have the <endian.h> header file. */
#define HAVE_ENDIAN_H 1
/* Define to 1 if you have the 'endutent' function. */
/* Define to 1 if you have the 'endutxent' function. */
/* Define to 1 if you have the 'explicit_bzero' function. */
#define HAVE_EXPLICIT_BZERO 1
/* Define to 1 if you have the 'fexecve' function. */
/* Define to 1 if you have the 'fork' function. */
#define HAVE_FORK 1
/* Define to 1 if you have the 'freeaddrinfo' function. */
#define HAVE_FREEADDRINFO 1
/* Define to 1 if you have the 'gai_strerror' function. */
#define HAVE_GAI_STRERROR 1
/* Define to 1 if you have the 'getaddrinfo' function. */
#define HAVE_GETADDRINFO 1
/* Define to 1 if you have the 'getgrouplist' function. */
/* Define to 1 if you have the 'getnameinfo' function. */
#define HAVE_GETNAMEINFO 1
/* Define to 1 if you have the 'getpass' function. */
#define HAVE_GETPASS 1
/* Define to 1 if you have the 'getrandom' function. */
#define HAVE_GETRANDOM 1
/* Define to 1 if you have the 'getspnam' function. */
/* Define to 1 if you have the 'getusershell' function. */
/* Define to 1 if you have the 'getutent' function. */
/* Define to 1 if you have the 'getutid' function. */
/* Define to 1 if you have the 'getutline' function. */
/* Define to 1 if you have the 'getutxent' function. */
/* Define to 1 if you have the 'getutxid' function. */
/* Define to 1 if you have the 'getutxline' function. */
/* Define to 1 if you have the 'htole64' function. */
/* Define to 1 if you have the <inttypes.h> header file. */
#define HAVE_INTTYPES_H 1
/* Define to 1 if you have the <lastlog.h> header file. */
/* Define to 1 if you have the <libgen.h> header file. */
/* Define to 1 if you have the 'pam' library (-lpam). */
/* Define to 1 if you have the <libutil.h> header file. */
/* Define to 1 if you have the 'z' library (-lz). */
/* Define to 1 if you have the <linux/pkt_sched.h> header file. */
/* Have login() function */
/* Define to 1 if you have the 'logout' function. */
/* Define to 1 if you have the 'logwtmp' function. */
/* Define to 1 if you have the 'mach_absolute_time' function. */
/* Define to 1 if you have the <mach/mach_time.h> header file. */
/* Define to 1 if you have the 'memset_s' function. */
/* Define to 1 if you have the <netdb.h> header file. */
#define HAVE_NETDB_H 1
/* Define to 1 if you have the <netinet/in.h> header file. */
#define HAVE_NETINET_IN_H 1
/* Define to 1 if you have the <netinet/in_systm.h> header file. */
/* Define to 1 if you have the <netinet/tcp.h> header file. */
#define HAVE_NETINET_TCP_H 1
/* Have openpty() function */
#define HAVE_OPENPTY /**/
/* Define to 1 if you have the 'pam_fail_delay' function. */
/* Define to 1 if you have the <pam/pam_appl.h> header file. */
/* Define to 1 if you have the <paths.h> header file. */
#define HAVE_PATHS_H 1
/* Define to 1 if you have the <pty.h> header file. */
#define HAVE_PTY_H 1
/* Define to 1 if you have the 'putenv' function. */
#define HAVE_PUTENV 1
/* Define to 1 if you have the 'pututline' function. */
/* Define to 1 if you have the 'pututxline' function. */
/* Define to 1 if you have the <security/pam_appl.h> header file. */
/* setresgid() function */
/* Define to 1 if you have the 'setutent' function. */
/* Define to 1 if you have the 'setutxent' function. */
/* Define to 1 if you have the <shadow.h> header file. */
/* Have static_assert */
#define HAVE_STATIC_ASSERT 1
/* Define to 1 if you have the <stdint.h> header file. */
#define HAVE_STDINT_H 1
/* Define to 1 if you have the <stdio.h> header file. */
#define HAVE_STDIO_H 1
/* Define to 1 if you have the <stdlib.h> header file. */
#define HAVE_STDLIB_H 1
/* Define to 1 if you have the <strings.h> header file. */
#define HAVE_STRINGS_H 1
/* Define to 1 if you have the <string.h> header file. */
#define HAVE_STRING_H 1
/* Define to 1 if you have the 'strlcat' function. */
#define HAVE_STRLCAT 1
/* Define to 1 if you have the 'strlcpy' function. */
#define HAVE_STRLCPY 1
/* Define to 1 if you have the <stropts.h> header file. */
/* Have struct addrinfo */
#define HAVE_STRUCT_ADDRINFO 1
/* Have struct in6_addr */
#define HAVE_STRUCT_IN6_ADDR 1
/* Have struct sockaddr_in6 */
#define HAVE_STRUCT_SOCKADDR_IN6 1
/* Define to 1 if the system has the type 'struct sockaddr_storage'. */
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
/* Define to 1 if 'ss_family' is a member of 'struct sockaddr_storage'. */
#define HAVE_STRUCT_SOCKADDR_STORAGE_SS_FAMILY 1
/* Define to 1 if 'ut_addr' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_addr_v6' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_host' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_id' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_syslen' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_time' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_tv' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_type' is a member of 'struct utmpx'. */
/* Define to 1 if 'ut_addr' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_addr_v6' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_exit' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_host' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_id' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_pid' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_time' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_tv' is a member of 'struct utmp'. */
/* Define to 1 if 'ut_type' is a member of 'struct utmp'. */
/* Define to 1 if you have the <sys/endian.h> header file. */
#define HAVE_SYS_ENDIAN_H 1
/* Define to 1 if you have the <sys/prctl.h> header file. */
#define HAVE_SYS_PRCTL_H 1
/* Define to 1 if you have the <sys/random.h> header file. */
#define HAVE_SYS_RANDOM_H 1
/* Define to 1 if you have the <sys/stat.h> header file. */
#define HAVE_SYS_STAT_H 1
/* Define to 1 if you have the <sys/types.h> header file. */
#define HAVE_SYS_TYPES_H 1
/* Define to 1 if you have the <sys/uio.h> header file. */
#define HAVE_SYS_UIO_H 1
/* Define to 1 if you have <sys/wait.h> that is POSIX.1 compatible. */
#define HAVE_SYS_WAIT_H 1
/* Define to 1 if the system has the type 'uint16_t'. */
#define HAVE_UINT16_T 1
/* Define to 1 if the system has the type 'uint32_t'. */
#define HAVE_UINT32_T 1
/* Define to 1 if the system has the type 'uint8_t'. */
#define HAVE_UINT8_T 1
/* Have _Static_assert */
#define HAVE_UNDERSCORE_STATIC_ASSERT 1
/* Define to 1 if you have the <unistd.h> header file. */
#define HAVE_UNISTD_H 1
/* Define to 1 if you have the 'updwtmp' function. */
/* Define to 1 if you have the <util.h> header file. */
/* Define to 1 if you have the 'utmpname' function. */
/* Define to 1 if you have the 'utmpxname' function. */
/* Define to 1 if you have the <utmpx.h> header file. */
/* Define to 1 if you have the <utmp.h> header file. */
/* Define to 1 if the system has the type 'u_int16_t'. */
#define HAVE_U_INT16_T 1
/* Define to 1 if the system has the type 'u_int32_t'. */
#define HAVE_U_INT32_T 1
/* Define to 1 if the system has the type 'u_int8_t'. */
#define HAVE_U_INT8_T 1
/* Define to 1 if you have the 'writev' function. */
#define HAVE_WRITEV 1
/* Define to 1 if you have the '_getpty' function. */
/* Define to the address where bug reports for this package should be sent. */
#define PACKAGE_BUGREPORT ""
/* Define to the full name of this package. */
#define PACKAGE_NAME ""
/* Define to the full name and version of this package. */
#define PACKAGE_STRING ""
/* Define to the one symbol short name of this package. */
#define PACKAGE_TARNAME ""
/* Define to the home page for this package. */
#define PACKAGE_URL ""
/* Define to the version of this package. */
#define PACKAGE_VERSION ""
/* Define to 1 if all of the C89 standard headers exist (not just the ones
   required in a freestanding environment). This macro is provided for
   backward compatibility; new code need not use it. */
#define STDC_HEADERS 1
/* Use /dev/ptmx */
/* Number of bits in a file offset, on hosts where this is settable. */
/* Use GNU extensions if glibc */
#define _GNU_SOURCE /**/
/* Define to 1 on platforms where this makes off_t a 64-bit type. */
/* Number of bits in time_t, on hosts where this is settable. */
/* Define to 1 on platforms where this makes time_t a 64-bit type. */
/* Define to empty if 'const' does not conform to ANSI C. */
/* Define as 'int' if <sys/types.h> doesn't define. */
/* Define to 'int' if <sys/types.h> does not define. */
/* Define as a signed integer type capable of holding a process identifier. */
/* Define as 'unsigned int' if <stddef.h> doesn't define. */
/* type to use in place of socklen_t if not defined */
/* Define as 'int' if <sys/types.h> doesn't define. */
