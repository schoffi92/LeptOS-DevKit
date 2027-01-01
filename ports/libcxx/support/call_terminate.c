/* call_terminate.c - __cxa_call_terminate: gcc 14 calls it where an
   exception leaves a noexcept function; libc++abi 12 does not have it.
   Built into libc++abi.a by build.sh. */
void *__cxa_begin_catch(void *);
void _ZSt9terminatev(void) __attribute__((noreturn));

__attribute__((noreturn)) void __cxa_call_terminate(void *exception)
{
    if (exception)
        __cxa_begin_catch(exception);
    _ZSt9terminatev();
}
