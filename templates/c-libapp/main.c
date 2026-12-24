/* myapp: a program that uses a library of its own pack, lib/libmyapp.so
   (libsrc/). On LeptOS, ld.so finds it in the pack's lib/ folder: the
   program records RUNPATH $ORIGIN/../lib (leptos-cc adds it). */
#include <stdio.h>
#include "myapp.h"

int main(int argc, char **argv)
{
    char line[64];
    myapp_greet(line, sizeof line, argc > 1 ? argv[1] : "LeptOS");
    puts(line);
    myapp_greet(line, sizeof line, "again");
    printf("%s (%d greetings from libmyapp.so)\n", line, myapp_greetings());
    return myapp_greetings() == 2 ? 0 : 1;
}
