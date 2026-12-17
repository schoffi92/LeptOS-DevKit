#pragma once

/*
 * Talking to the login greeter. The greeter registers this name and listens for
 * messages from the running session. Right now there is one: a request to lock
 * the screen (the desktop's "Lock" menu). The greeter puts up its login screen,
 * grabs input, and asks for the session user's password before letting them back
 * in; "Switch user" on that screen logs out and offers the full user list.
 */

#define GREETER_NAME "greeter"

#define GREETER_MSG_LOCK 0x2000     /* please lock the screen */
