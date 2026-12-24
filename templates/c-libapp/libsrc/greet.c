/* libmyapp.so's code. Everything here not static is exported: the program,
   or another library of the pack's, can call it. */
#include <stdio.h>
#include "myapp.h"

static int count;

int myapp_greet(char *out, int cap, const char *who)
{
    count++;
    return snprintf(out, (size_t)cap, "Hello, %s!", who);
}

int myapp_greetings(void)
{
    return count;
}
