/* config-leptos.h - vim's config.h on LeptOS, for build-leptos.sh.
 * Made by ports/mk-leptos.sh: do not edit. */
/* auto/config.h.  Generated from config.h.in by configure.  */
/*
 * config.h.in.  Originally generated automatically from configure.ac by
 * autoheader and manually changed after that.
 */
/* Define if we have EBCDIC code */
/* Define unless no X support found */
/* Define unless no Wayland support found */
/* Define when terminfo support found */
#define TERMINFO 1
/* Define when termcap.h contains ospeed */
#define HAVE_OSPEED 1
/* Define when ospeed can be extern */
/* Define when termcap.h contains UP, BC and PC */
#define HAVE_UP_BC_PC 1
/* Define when UP, BC and PC can be extern */
/* Define when termcap.h defines outfuntype */
/* Define when del_curterm() is available */
#define HAVE_DEL_CURTERM 1
/* Define when __DATE__ " " __TIME__ can be used */
#define HAVE_DATE_TIME 1
/* Defined from $SOURCE_DATE_EPOCH, used as the build date */
/* Define when __attribute__((unused)) can be used */
#define HAVE_ATTRIBUTE_UNUSED 1
/* defined always when using configure */
#define UNIX 1
/* Defined to the size of an int */
#define VIM_SIZEOF_INT 4
/* Defined to the size of a long */
#define VIM_SIZEOF_LONG 8
/* Defined to the size of off_t */
#define SIZEOF_OFF_T 8
/* Defined to the size of time_t */
#define SIZEOF_TIME_T 8
/* Define when wchar_t is only 2 bytes. */
/*
 * If we cannot trust one of the following from the libraries, we use our
 * own safe but probably slower vim_memmove().
 */
#define USEMEMMOVE 1
/* Define when "man -s 2" is to be used */
#define USEMAN_S 1
/* Define to empty if the keyword does not work.  */
/* Define to empty if the keyword does not work.  */
/* Define to `int' if <sys/types.h> doesn't define.  */
/* Define to `long' if <sys/types.h> doesn't define.  */
/* Define to `long' if <sys/types.h> doesn't define.  */
/* Define to `unsigned' if <sys/types.h> doesn't define.  */
/* Define to `int' if <sys/types.h> doesn't define.  */
/* Define to `unsigned int' or other type that is 32 bit.  */
/* Define to `int' if <sys/types.h> doesn't define.  */
/* Define to `long' if <sys/types.h> doesn't define.  */
/* Define to `unsigned' if <sys/types.h> doesn't define.  */
/* Define on big-endian machines */
/* Define to `unsigned long' if <sys/types.h> doesn't define.  */
#define rlim_t unsigned long
/* Define to `struct sigaltstack' if <signal.h> doesn't define.  */
/* Define if stack_t has the ss_base field. */
/* Define if you can safely include both <sys/time.h> and <time.h>.  */
/* Define if you can safely include both <sys/time.h> and <sys/select.h>.  */
#define SYS_SELECT_WITH_SYS_TIME 1
/* Define to a typecast for select() arguments 2, 3 and 4. */
#define SELECT_TYPE_ARG234 (fd_set *)
/* Define if you have /dev/ptc */
/* Define if you have Sys4 ptys */
/* Define to range of pty names to try */
/* Define if struct sigcontext is present */
#define HAVE_SIGCONTEXT 1
/* Define if toupper/tolower only work on lower/uppercase characters */
/* Define if stat() ignores a trailing slash */
/* Define to nanoseconds field of struct stat */
#define ST_MTIM_NSEC st_mtim.tv_nsec
/* Define if tgetstr() has a second argument that is (char *) */
/* Define if tgetent() returns zero for an error */
#define TGETENT_ZERO_ERR 0
/* Define if the getcwd() function should not be used.  */
/* Define if you the function: */
#define HAVE_FCHOWN 1
#define HAVE_FSEEKO 1
#define HAVE_FSYNC 1
#define HAVE_FTRUNCATE 1
#define HAVE_GETCWD 1
#define HAVE_GETPGID 1
#define HAVE_GETPWNAM 1
#define HAVE_GETPWUID 1
#define HAVE_GETTIMEOFDAY 1
#define HAVE_ICONV 1
#define HAVE_INET_NTOP 1
#define HAVE_LOCALTIME_R 1
#define HAVE_LSTAT 1
#define HAVE_MEMSET 1
#define HAVE_MKDTEMP 1
#define HAVE_NANOSLEEP 1
#define HAVE_NL_LANGINFO_CODESET 1
#define HAVE_OPENDIR 1
#define HAVE_PUTENV 1
#define HAVE_QSORT 1
#define HAVE_READLINK 1
#define HAVE_RENAME 1
#define HAVE_SELECT 1
#define HAVE_SETENV 1
#define HAVE_SETPGID 1
#define HAVE_SETSID 1
#define HAVE_SIGACTION 1
#define HAVE_SIGALTSTACK 1
#define HAVE_SIGSETJMP 1
#define HAVE_SIGPROCMASK 1
#define HAVE_STRCASECMP 1
#define HAVE_STRCOLL 1
#define HAVE_STRERROR 1
#define HAVE_STRFTIME 1
#define HAVE_STRNCASECMP 1
#define HAVE_STRPBRK 1
#define HAVE_STRPTIME 1
#define HAVE_STRTOL 1
#define HAVE_ST_BLKSIZE 1
#define HAVE_SYSCONF 1
#define HAVE_TGETENT 1
#define HAVE_TOWLOWER 1
#define HAVE_TOWUPPER 1
#define HAVE_ISWUPPER 1
#define HAVE_TZSET 1
#define HAVE_UNSETENV 1
#define HAVE_USLEEP 1
#define HAVE_UTIME 1
#define HAVE_MBLEN 1
#define HAVE_CLOCK_GETTIME 1
/* Define, if needed, for accessing large files. */
/* Define if you do not have utime(), but do have the utimes() function. */
#define HAVE_UTIMES 1
/* Define if you have the header file: */
#define HAVE_DIRENT_H 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_ICONV_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LANGINFO_H 1
#define HAVE_LIBGEN_H 1
#define HAVE_LIBINTL_H 1
#define HAVE_LOCALE_H 1
#define HAVE_MATH_H 1
#define HAVE_POLL_H 1
#define HAVE_PWD_H 1
#define HAVE_SETJMP_H 1
#define HAVE_STDINT_H 1
#define HAVE_STRINGS_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_RESOURCE_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_UTSNAME_H 1
#define HAVE_TERMCAP_H 1
#define HAVE_TERMIOS_H 1
#define HAVE_WCHAR_H 1
#define HAVE_WCTYPE_H 1
#define HAVE_UNISTD_H 1
#define HAVE_UTIME_H 1
/* Define to the type of the XpmAttributes type. */
/* Define if you have <sys/wait.h> that is POSIX.1 compatible.  */
#define HAVE_SYS_WAIT_H 1
/* This is currently unused in vim: */
/* Define if you have the ANSI C header files. */
/* instead, we check a few STDC things ourselves */
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
/* Define if strings.h cannot be included when strings.h already is */
/* Define if you want tiny features. */
/* Define if you want normal features. */
/* Define if you want huge features. */
#define FEAT_HUGE 1
/* Define if you want to include the Lua interpreter. */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define if you want to include the MzScheme interpreter. */
/* Define if you want to include the Perl interpreter. */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define if you want to include the Python interpreter. */
/* Define if you want to include the Python3 interpreter. */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define if compiled against Python 3 stable ABI / limited API */
/* Define if dynamic python does not require RTLD_GLOBAL */
/* Define if dynamic python3 does not require RTLD_GLOBAL */
/* Define if you want to include the Ruby interpreter. */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define if you want to include the Tcl interpreter. */
/* Define for linking via dlopen() or LoadLibrary() */
/* Define if you want to add support for ACL */
/* Define if pango_shape_full() is available. */
/* Define if you want to add support of GPM (Linux console mouse daemon) */
/* Define if you want to add support of sysmouse (*BSD console mouse) */
/* Define if you want to include the Cscope interface. */
#define ENABLE_CSCOPE 1
/* Define if you don't want to include right-left support. */
/* Define if you don't want to include Arabic support. */
/* Define if you want to always define a server name at vim startup. */
/* Define if you want to use sockets for clientserver communication. */
/* Define if you want to include fontset support. */
/* Define if you want to include XIM support. */
/* Define if you use GTK and want GNOME support. */
/* Define if you use KDE and want KDE Toolbar support. */
/* Define if your X has own locale library */
/* Define if we have dlfcn.h. */
#define HAVE_DLFCN_H 1
/* Define if there is a working gettext(). */
/* Define if there is a working bind_textdomain_codeset(). */
/* Define if there is a working dgettext(). */
/* Define if there is a working dngettext(). */
/* Define if _nl_msg_cat_cntr is present. */
/* Define if we have dlopen() */
#define HAVE_DLOPEN 1
/* Define if we have dlsym() */
#define HAVE_DLSYM 1
/* Define if we have dl.h. */
/* Define if we have shl_load() */
/* Define if we can use IPv6 networking. */
#define FEAT_IPV6 1
/* Define if you want to include NetBeans integration. */
/* Define if you want to include process communication. */
#define FEAT_JOB_CHANNEL 1
/* Define if you want to include terminal emulator support. */
#define FEAT_TERMINAL 1
// Define default global runtime path.
// Define default global runtime after path.
/* Define name of who modified a released Vim */
/* Define if you want XSMP interaction as well as vanilla swapfile safety */
#define USE_XSMP_INTERACT 1
/* Define if fcntl()'s F_SETFD command knows about FD_CLOEXEC */
#define HAVE_FD_CLOEXEC 1
/* Define if /proc/self/exe or similar can be read */
#define PROC_EXE_LINK "/proc/self/exe"
/* Define if you want Cygwin to use the WIN32 clipboard, not compatible with X11*/
/* Define if we have AvailabilityMacros.h on Mac OS X */
/* Define if Xutf8SetWMProperties() is in an X library. */
/* Define if GResource is used to load icons */
/* Define if GTK+ GUI is to be linked against GTK+ 3 */
/* Define if GTK GUI is to be linked against GTK 4 */
/* Define to use Pango and Cairo for hardcopy printing */
/* Define if we have isinf() */
#define HAVE_ISINF 1
/* Define if we have isnan() */
#define HAVE_ISNAN 1
/* Define if we have dirfd() */
/* Define if we have flock() */
/* Define to inline symbol or empty */
/* Define if _SC_SIGSTKSZ is available via sysconf() */
/* Define if you want to load libgpm dynamically */
/* Define if pixman library is available */
