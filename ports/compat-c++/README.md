# Headers for C++

Some of LeptOS's headers have come without `extern "C"`: `<spawn.h>`,
`<utime.h>`, `<pty.h>`, and in `<sys/>` `statvfs.h`, `random.h`, `utsname.h`,
`ioctl.h`, `termios.h` and `stat.h`. A C++ program that calls them compiles, but
does not link. The devkit's headers here have it, but a new devkit from LeptOS
can lose it again (it has before), and LeptOS's own `/usr/include` may not have
it. With this folder first (`-I<devkit>/ports/compat-c++`) a program links
either way: each header here includes the real one inside `extern "C"`.
