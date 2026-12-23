/* dso_handle.c - __dso_handle for C++ programs on LeptOS. The compiler
   passes it to __cxa_atexit with each static object's destructor; gcc's
   crtbegin.o defines it, which LeptOS's programs do not link. A program is
   one "DSO": this is its handle. Built into libc++abi.a by build.sh. */
void *__dso_handle __attribute__((visibility("hidden"))) = &__dso_handle;
