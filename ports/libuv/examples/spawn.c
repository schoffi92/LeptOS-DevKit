/* spawn.c - libuv on LeptOS: start a program, read what it writes through a
 * pipe, report how it ended; end a second one with uv_kill; a timer.
 *
 *   cd ports/libuv && leptos-cc -O2 -I dist/include -o uvspawn examples/spawn.c dist/lib/libuv.a
 *   uvspawn                   (runs "echo hello from a child", then "sleep 30")
 *   uvspawn ls -l /           (or any program and its arguments)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uv.h"

/* LeptOS starts a program on 16 KiB of stack unless it asks for more. */
const size_t posix_stack_size = 256 * 1024;

static uv_loop_t* loop;
static uv_pipe_t out;
static uv_process_t child;
static uv_process_t sleeper;
static uv_timer_t timer;
static uint64_t started;

static void on_alloc(uv_handle_t* h, size_t suggested, uv_buf_t* buf) {
  static char space[4096];
  (void) h;
  (void) suggested;
  *buf = uv_buf_init(space, sizeof(space));
}

static void on_read(uv_stream_t* s, ssize_t n, const uv_buf_t* buf) {
  if (n > 0)
    fwrite(buf->base, 1, (size_t) n, stdout);
  else if (n < 0) {
    if (n != UV_EOF)
      fprintf(stderr, "read: %s\n", uv_strerror((int) n));
    uv_close((uv_handle_t*) s, NULL);
  }
}

static void on_exit_cb(uv_process_t* p, int64_t status, int signal) {
  printf("[%s ended: exit status %d, signal %d, after %d ms]\n",
         p == &child ? "child" : "sleeper", (int) status, signal,
         (int) (uv_now(loop) - started));
  uv_close((uv_handle_t*) p, NULL);
}

static void on_timer(uv_timer_t* t) {
  int err;

  (void) t;
  err = uv_process_kill(&sleeper, SIGTERM);
  printf("[timer: killing the sleeper: %s]\n", err ? uv_strerror(err) : "ok");
}

static int start(uv_process_t* p, char** args, uv_stdio_container_t* stdio) {
  uv_process_options_t o;
  int err;

  memset(&o, 0, sizeof(o));
  o.file = args[0];
  o.args = args;
  o.exit_cb = on_exit_cb;
  o.stdio_count = 3;
  o.stdio = stdio;
  err = uv_spawn(loop, p, &o);
  if (err)
    fprintf(stderr, "spawn %s: %s\n", args[0], uv_strerror(err));
  return err;
}

int main(int argc, char** argv) {
  char* echo[] = { "echo", "hello from a child", NULL };
  char* sleep30[] = { "sleep", "30", NULL };
  uv_stdio_container_t stdio[3];
  char cwd[256];
  size_t n;

  argv = uv_setup_args(argc, argv);
  loop = uv_default_loop();
  started = uv_now(loop);

  n = sizeof(cwd);
  if (uv_cwd(cwd, &n) == 0)
    printf("[libuv %s, in %s]\n", uv_version_string(), cwd);

  /* The first: its stdout into a pipe we read. */
  uv_pipe_init(loop, &out, 0);
  stdio[0].flags = UV_IGNORE;
  stdio[1].flags = UV_CREATE_PIPE | UV_WRITABLE_PIPE;
  stdio[1].data.stream = (uv_stream_t*) &out;
  stdio[2].flags = UV_INHERIT_FD;
  stdio[2].data.fd = 2;
  if (start(&child, argc > 1 ? argv + 1 : echo, stdio) == 0)
    uv_read_start((uv_stream_t*) &out, on_alloc, on_read);
  else
    uv_close((uv_handle_t*) &out, NULL);

  /* The second, only when running the demo: ended after 500 ms. */
  if (argc == 1) {
    stdio[1].flags = UV_INHERIT_FD;
    stdio[1].data.fd = 1;
    if (start(&sleeper, sleep30, stdio) == 0) {
      uv_timer_init(loop, &timer);
      uv_timer_start(&timer, on_timer, 500, 0);
    }
  }

  uv_run(loop, UV_RUN_DEFAULT);
  uv_loop_close(loop);
  return 0;
}
