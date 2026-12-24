/* libmyapp.so: the app's own library (libsrc/). */
#ifndef MYAPP_H
#define MYAPP_H

/* "Hello, <who>!" into out (cap bytes); the length it wanted. */
int myapp_greet(char *out, int cap, const char *who);

/* How many times myapp_greet was called: the library's own state. */
int myapp_greetings(void);

#endif
