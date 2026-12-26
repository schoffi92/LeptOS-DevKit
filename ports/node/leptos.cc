// leptos.cc - what Node needs on LeptOS that LeptOS's libc does not have.
// node.gyp builds it into node when node_leptos is true (build.sh).

#include <errno.h>
#include <grp.h>
#include <netdb.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/resource.h>   // include/sys/resource.h: the limits' names
#include <sys/utsname.h>
#include <unistd.h>

extern "C" {

// LeptOS starts a program on a 16 KiB stack unless it asks for more. V8's
// own limit (--stack-size) is under 1 MiB of this; the rest is for C++
// frames below it and for native addons' calls. (extern: a const of C++'s
// would be this file's own, and libc would not see it.)
extern const size_t posix_stack_size = 8 * 1024 * 1024;

// The limits as LeptOS has them: 32 descriptors, the main stack above, no
// core files; nothing else is limited but memory itself.
int getrlimit(int resource, struct rlimit* rlim) {
  rlim_t v = RLIM_INFINITY;

  switch (resource) {
    case RLIMIT_NOFILE: {
      long n = sysconf(_SC_OPEN_MAX);
      v = n > 0 ? (rlim_t)n : 32;
      break;
    }
    case RLIMIT_STACK:
      v = posix_stack_size;
      break;
    case RLIMIT_CORE:
      v = 0;
      break;
    case RLIMIT_CPU: case RLIMIT_FSIZE: case RLIMIT_DATA: case RLIMIT_RSS:
    case RLIMIT_NPROC: case RLIMIT_MEMLOCK: case RLIMIT_AS:
      break;
    default:
      errno = EINVAL;
      return -1;
  }
  rlim->rlim_cur = v;
  rlim->rlim_max = v;
  return 0;
}

// No limit can be changed: asking for what there is succeeds, anything
// else is refused.
int setrlimit(int resource, const struct rlimit* rlim) {
  struct rlimit now;

  if (getrlimit(resource, &now) != 0)
    return -1;
  if (rlim->rlim_cur == now.rlim_cur && rlim->rlim_max == now.rlim_max)
    return 0;
  errno = EPERM;
  return -1;
}

// LeptOS has no supplementary groups: process.setgroups([]) is all there
// is to do; other lists, and process.initgroups, throw EPERM (as for a
// process that is not root on Linux).
int setgroups(int ngroups, const gid_t* list) {
  (void)list;
  if (ngroups == 0)
    return 0;
  errno = EPERM;
  return -1;
}

int initgroups(const char* user, gid_t group) {
  (void)user;
  (void)group;
  errno = EPERM;
  return -1;
}

// The machine's name is uname's (c-ares' default domain; os.hostname()
// asks libuv, which does the same).
int gethostname(char* name, size_t len) {
  struct utsname u;

  if (uname(&u) != 0)
    return -1;
  if (strlen(u.nodename) >= len) {
    errno = ENAMETOOLONG;
    return -1;
  }
  strcpy(name, u.nodename);
  return 0;
}

// getgrnam's answer, copied into the caller's buffer (process.setgid and
// the like take a group's name).
int getgrnam_r(const char* name, struct group* grp, char* buf, size_t len,
               struct group** result) {
  struct group* g;
  size_t need, n = 0, i;
  char* p;
  char** mem;

  *result = nullptr;
  errno = 0;
  g = getgrnam(name);
  if (g == nullptr)
    return errno;                       // 0: no such group
  need = strlen(g->gr_name) + 1 + (g->gr_passwd ? strlen(g->gr_passwd) : 0) + 1;
  if (g->gr_mem)
    for (; g->gr_mem[n]; n++)
      need += strlen(g->gr_mem[n]) + 1;
  need += (n + 1) * sizeof(char*) + alignof(char*);
  if (need > len)
    return ERANGE;
  // The member list first (aligned), then the strings.
  p = buf + (alignof(char*) - (uintptr_t)buf % alignof(char*)) % alignof(char*);
  mem = reinterpret_cast<char**>(p);
  p += (n + 1) * sizeof(char*);
  grp->gr_gid = g->gr_gid;
  grp->gr_name = strcpy(p, g->gr_name);
  p += strlen(p) + 1;
  grp->gr_passwd = strcpy(p, g->gr_passwd ? g->gr_passwd : "");
  p += strlen(p) + 1;
  for (i = 0; i < n; i++) {
    mem[i] = strcpy(p, g->gr_mem[i]);
    p += strlen(p) + 1;
  }
  mem[n] = nullptr;
  grp->gr_mem = mem;
  *result = grp;
  return 0;
}

// LeptOS has no services database: c-ares' dns.lookupService() gives the
// port's number as its service.
int getservbyport_r(int port, const char* proto, struct servent* buf,
                    char* data, size_t len, struct servent** result) {
  (void)port;
  (void)proto;
  (void)buf;
  (void)data;
  (void)len;
  *result = nullptr;
  return ENOENT;
}

}  // extern "C"
