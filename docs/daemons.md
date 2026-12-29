# Daemons and the daemon manager

A daemon is a program that runs in the background with no window: a
server, a watcher, something done on a timer. On LeptOS the daemon
manager, `svcd`, starts the system's daemons at boot, keeps them running,
and stops, pauses and resumes them when asked. A daemon can be written
in C (with `libdaemon`) or in Lua (with `require "daemon"`), and ships
as a `.lapp` pack of type `native-daemon` or `lua-daemon`.

    daemon                         what is there, and its state
    sudo pkg install /ticker.lapp   install a daemon pack: it starts
    sudo daemon pause ticker       on_pause, then frozen
    sudo daemon resume ticker      on_resume, and it goes on
    daemon log ticker              what it wrote (root: sudo)

Settings > Daemons does the same with buttons (`settings.md`).

## Daemons

Each file `/etc/daemons/<name>.conf` is one daemon, named after the
file:

    # /etc/daemons/hello.conf
    app = hello                 # a daemon pack ... or
    exec = /sbin/foo -v         # ... a program, with its arguments
    args = --quiet              # more arguments (after the manifest's)
    user = jack                 # who it runs as (root if not given)
    enable = yes                # start it at boot (yes, or no: by hand)
    restart = on-failure        # no, on-failure (the default), always
    after = netd-up other       # start these daemons first
    essential = yes             # the system needs it (no is the default)
    stop_timeout = 5            # seconds between SIGTERM and SIGKILL

| Key | What it is |
|---|---|
| `app` | An installed pack of type `native-daemon` or `lua-daemon`: svcd asks regd where it is mounted and runs its `entry` (below). |
| `exec` | Instead of `app`: a program by its full path, with arguments. |
| `args` | More arguments, after the manifest's (or `exec`'s). |
| `user` | The account it runs as, from `/etc/passwd`; `root` if left out. Its `HOME` and `USER` are that account's. |
| `enable` | `yes`: started at boot (and when the file appears). `no`: only by `daemon start`. |
| `restart` | When it ends by itself: `no` (leave it), `on-failure` (start it again if it ended with a non-zero status or a signal) or `always`. |
| `after` | Daemons started before this one, by name, separated by spaces. |
| `essential` | `yes`: it cannot be stopped, paused or disabled, only restarted. |
| `stop_timeout` | Seconds from SIGTERM to SIGKILL when it is stopped (5). |

Like init's launch list, a file is believed only if root alone can change
it (and the directory), and so is the program it names. Writing one needs
root, and so does `daemon reload`, which reads the directory again: a
new file starts (if enabled), a removed one stops and goes, a changed one
takes effect at its next start.

The system's own daemons are such files too: `audiod`, `audnull`,
`greeter`, `netd`, `powerd`, `sudod`, `timesync` and `virtd`. `greeter`, `powerd` and `sudod`
are essential. What must come before them, in order (disks, mounts, the
registry), is in `/kernel/launch.list` (`boot.md`). LeptOS's native
programs write to the kernel log, not to the daemon's.

The folder was `/etc/services.d` until 2026-12-29. A file found there moves
to `/etc/daemons` at boot and at `daemon reload`, unless one of its name
is there already.

`pkg install` writes the file for a daemon pack (see "Packs" below), so
by hand is only needed for a program that is not a pack.

## States

| State | Meaning |
|---|---|
| stopped | Not running, and nothing to do. |
| starting | Waiting for its `after` daemons, or for its restart delay. |
| running | Running (the pid is shown). |
| stopping | SIGTERM sent; SIGKILL after `stop_timeout`. |
| paused | Stopped by SIGTSTP (frozen) until resumed. |
| failed | It could not start (no such pack, a refused program, no log), it ended with an error and `restart = no`, or it ended five times within a minute. `daemon status NAME` says why. |

A daemon that ends by itself is started again as `restart` says, after
1, 2, 4 ... up to 32 seconds; five ends within a minute and it is failed
until started again by hand.

## What a daemon gets

- Its own process group (and so its own signals: stopping and pausing
  reach every process it started).
- Standard input `/dev/null`; standard output and error appended to
  `/var/log/daemons/<name>.log` (mode 0640, root's), which also gets a
  line from svcd at each start, pause, resume and end. A log over
  512 KiB is kept as `.log.1` at the next start.
- An environment of `PATH=/bin:/sbin`, `HOME`, `USER`, `LEPT_SERVICE`
  (the daemon's name) and, for a pack, `LEPT_APP` and `LEPT_APP_DIR`
  (the pack's name and mount point).
- Signals from svcd: SIGTERM to stop, SIGTSTP to pause, SIGCONT to resume,
  SIGKILL after `stop_timeout` if it has not ended.

A plain program (no libdaemon) works too: SIGTERM ends it, SIGTSTP stops
it at once, SIGCONT continues it.

## The daemon command

    daemon [list]                 every daemon: state, pid, at boot, restarts
    daemon status NAME            one, in full (why it failed, too)
    daemon start NAME             start it (root)
    daemon stop NAME              stop it, and wait until it has ended (root)
    daemon restart NAME           stop, then start (root)
    daemon pause NAME             SIGTSTP: on_pause, then frozen (root)
    daemon resume NAME            SIGCONT: it goes on, on_resume (root)
    daemon enable NAME            start it at boot: "enable = yes" in its file (root)
    daemon disable NAME           not at boot: "enable = no" (root)
    daemon reload                 read /etc/daemons again (root)
    daemon log NAME [-n LINES]    the end of its log (20 lines; root)

Anyone may list; changes and logs are root's (`sudo daemon ...`). The
exit status is 0, 1 (refused or failed) or 2 (wrong use). A change that
worked ends with the line `daemon: done`, which Settings looks for.

## Pausing

Pausing is "a callback, then frozen": svcd sends SIGTSTP, a libdaemon
daemon runs its `on_pause` and then stops itself (SIGSTOP), and svcd sees
it stopped (`waitpid` with `WUNTRACED`) and calls it paused. A frozen
process uses no CPU and its timers do not run. Resuming sends SIGCONT;
the daemon goes on and runs `on_resume`.

A pause that arrives before the daemon's loop has started (while its
`on_start`, or a Lua script's top level, is still running) only freezes
it: the callbacks are for a daemon that is up. Tests that pause a daemon
wait for a line that `on_start` logs first.

## A daemon in C: libdaemon

`/lib/libdaemon.so` (`<ldaemon.h>`) is a daemon's main loop. It turns
svcd's signals into calls of the daemon's functions, always from the
loop, never from a signal handler, so they may do anything:

    #include <ldaemon.h>

    static void beat(void *ud) { ldaemon_log("still here"); }

    static int start(void *ud)
    {
        ldaemon_every(60000, beat, ud);
        return 0;                       /* non-zero: the daemon ends with it */
    }

    int main(void)
    {
        struct ldaemon_events ev = { .on_start = start };
        return ldaemon_run(&ev, NULL);
    }

| Function | What it does |
|---|---|
| `ldaemon_run(ev, ud)` | The loop: `on_start` first, then events, timers and watched descriptors until a stop. Returns the exit status: `on_start`'s if it failed, else `ldaemon_quit`'s (0 after a stop). |
| `ev->on_start`, `on_stop`, `on_pause`, `on_resume` | The four events; any may be NULL. `on_stop` runs on SIGTERM (or SIGINT), then `ldaemon_run` returns. |
| `ldaemon_every(ms, fn, ud)`, `ldaemon_after(ms, fn, ud)` | A repeating or one-shot timer; its id (> 0), or -1 (at most 32). |
| `ldaemon_cancel(id)` | Stop a timer. |
| `ldaemon_watch(fd, events, fn, ud)`, `ldaemon_unwatch(fd)` | Call `fn(fd, revents, ud)` when a socket, pipe or terminal is ready (`POLLIN`, `POLLOUT`); at most 16. |
| `ldaemon_quit(status)` | End the loop after the current call (`on_stop` is not called). |
| `ldaemon_log(fmt, ...)` | A line in the log: `2026-12-22 18:01:02 <text>` (UTC). |
| `ldaemon_name()` | The daemon's name (`LEPT_SERVICE`), or `""` when run by hand. |

`ldaemon_run` blocks SIGTERM, SIGINT, SIGTSTP and SIGCONT and takes them
with `sigtimedwait`. A program the daemon starts inherits that blocked
set: give it `POSIX_SPAWN_SETSIGMASK` with an empty set, or it cannot be
stopped by these signals.

Run by hand, a libdaemon program works the same: Ctrl+C stops it, Ctrl+Z
pauses it, `fg` resumes it. The example is `ticker`
(`src/user/apps/ticker/ticker.c`, the `/ticker.lapp` pack); the devkit's
template is `c-daemon` (`lapp-new c-daemon mydaemon`); `leptos-cc` links
libdaemon itself.

## A daemon in Lua: require "daemon"

    local daemon = require "daemon"

    local function tick() daemon.log("tick") end

    function daemon.on_start()  daemon.every(10000, tick) end
    function daemon.on_pause()  daemon.log("pausing")     end
    function daemon.on_resume() daemon.log("resumed")     end
    function daemon.on_stop()   daemon.log("bye")         end

The script only defines what it wants. svcd runs a `lua-daemon` pack's
script as `/bin/lua --daemon <pack> <script> <args>`: Lua checks the
manifest's `lua` needs (without asking: a problem is logged and it does
not start), runs the script, then starts the loop when the script has
ended.

| Name | What it is |
|---|---|
| `daemon.on_start`, `on_stop`, `on_pause`, `on_resume` | The events; any left out means "nothing to do". `on_start` returning `false` or raising an error ends the daemon with status 1 (and so `failed` with `restart = no`). |
| `daemon.every(ms, fn)`, `daemon.after(ms, fn)` | A repeating or one-shot timer; returns its id. |
| `daemon.cancel(id)` | Stop a timer. |
| `daemon.log(...)` | A time-stamped line in the log: the values with `tostring`, between spaces. |
| `daemon.name()` | The daemon's name (`""` by hand). |
| `daemon.quit([status])` | End the loop (`on_stop` is not called). |
| `daemon.run()` | The loop, for a script run by hand (`lua myd.lua`); once. |

The callbacks run one at a time from libdaemon's loop. An error in one
(other than `on_start`) is logged, `on_pause failed: script.lua:12: ...`,
and the daemon goes on. A field that is not a function is logged too.

The module's version is 1.0: a pack asks for it as
`"modules": { "daemon": "1.0" }`. It is not in the simulator, which has no
daemon manager. The example is `lticker`
(`src/packs/lticker/lticker.lua`, the `/lticker.lapp` pack).

## Packs

A daemon ships as a pack like an app (`manifest.md`), of type
`native-daemon` (a program, `entry.exec`) or `lua-daemon` (a script for
the system's Lua, `entry.script`, and a `lua` block), with a `service`
object for its file in `/etc/daemons`:

    "type": "native-daemon",
    "entry": { "exec": "bin/ticker", "args": ["--every", "5"] },
    "service": { "user": "guest", "enable": true, "restart": "on-failure" },

| `service` key | Default | Written as |
|---|---|---|
| `user` | `"root"` | `user = ` |
| `enable` | `true` | `enable = yes` or `no` |
| `restart` | `"on-failure"` | `restart = ` (`no`, `on-failure`, `always`) |
| `after` | none | `after = ` (names separated by spaces) |

`pkg install` installs the pack, writes `/etc/daemons/<name>.conf`
(beginning `# written by pkg install`), and asks svcd to reload: an
enabled daemon starts at once. A file already there is kept (a reinstall
does not overwrite your edits; `daemon restart` runs the new version).
`pkg remove` deletes pkg's file, waits for svcd to stop the daemon, then
removes the pack; a file you wrote yourself is kept and the daemon only
stopped.

`applaunch` refuses daemon packs (they are not started from a desktop),
and `mkpack` checks them: a `native-daemon` must have its `entry.exec` in
the pack, a `lua-daemon` its script and `lua` block, and not bundle
`bin/lua`.

## Limits

- System daemons only: a daemon runs as the account in its file, chosen
  by root. Daemons of a user's own (started at login, stopped at logout)
  are not done.
- At most 48 daemons; names up to 31 characters.
- `after` orders the starts; it does not wait until a daemon is ready,
  only until it is running.
- No socket activation, no watchdog, no dependencies between stops.

## Tests

`svctest` (the `tests` pack, at boot) checks a start as a user, stop,
each restart policy, SIGKILL after the timeout, enable and disable, the
refusal to stop an essential one, a file in the old folder, the
log, pause and resume of a plain program and of a libdaemon one, `pkg
install` and `pkg remove` of the ticker pack, and the Lua daemons:
`lticker`'s lifecycle, an `on_start` returning false (failed, logged),
and an `on_pause` error that the daemon survives. `posixtest` checks
sudo on a terminal, which Settings > Daemons relies on.
