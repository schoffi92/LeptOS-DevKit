# Headers for C++

Some of LeptOS's headers declare functions without `extern "C"`: `<spawn.h>`,
`<utime.h>`, `<pty.h>`, and in `<sys/>` `statvfs.h`, `random.h`, `utsname.h`,
`ioctl.h`, `termios.h` and `stat.h`. A C++ program that calls them compiles, but
does not link. With this folder first (`-I<devkit>/ports/compat-c++`) it does:
each header here includes the real one inside `extern "C"`.
