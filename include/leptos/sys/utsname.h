/*
 * sys/utsname.h - uname(): which system this is (POSIX).
 */
#ifndef _SYS_UTSNAME_H
#define _SYS_UTSNAME_H

#define _UTSNAME_LENGTH 65

struct utsname {
    char sysname[_UTSNAME_LENGTH];      /* "LeptOS" */
    char nodename[_UTSNAME_LENGTH];     /* this computer's name (/etc/hostname): "leptos" */
    char release[_UTSNAME_LENGTH];      /* the release, VERSION_ID in /etc/os-release */
    char version[_UTSNAME_LENGTH];      /* VERSION there: "2027.1 (Whisker)" */
    char machine[_UTSNAME_LENGTH];      /* "x86_64" */
};

#ifdef __cplusplus
extern "C" {
#endif

int uname(struct utsname *u);

#ifdef __cplusplus
}
#endif

#endif
