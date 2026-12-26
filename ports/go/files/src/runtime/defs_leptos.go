// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build ignore

/*
Input to cgo -godefs, for LeptOS's C library (ports/go/mkdefs.sh):

	GOARCH=amd64 go tool cgo -godefs defs_leptos.go >defs_leptos_amd64.go

The same file, run against glibc's headers, gives the constants of the
host test build (tag leptoshost, ports/go/test).
*/

package runtime

/*
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
*/
import "C"

const (
	_EINTR       = C.EINTR
	_EBADF       = C.EBADF
	_EFAULT      = C.EFAULT
	_EAGAIN      = C.EAGAIN
	_ENOMEM      = C.ENOMEM
	_ETIMEDOUT   = C.ETIMEDOUT
	_EWOULDBLOCK = C.EWOULDBLOCK
	_EINPROGRESS = C.EINPROGRESS

	_PROT_NONE  = C.PROT_NONE
	_PROT_READ  = C.PROT_READ
	_PROT_WRITE = C.PROT_WRITE
	_PROT_EXEC  = C.PROT_EXEC

	_MAP_ANON    = C.MAP_ANONYMOUS
	_MAP_PRIVATE = C.MAP_PRIVATE
	_MAP_FIXED   = C.MAP_FIXED

	_SA_SIGINFO = C.SA_SIGINFO
	_SA_RESTART = C.SA_RESTART
	_SA_ONSTACK = C.SA_ONSTACK

	_SIGHUP    = C.SIGHUP
	_SIGINT    = C.SIGINT
	_SIGQUIT   = C.SIGQUIT
	_SIGILL    = C.SIGILL
	_SIGTRAP   = C.SIGTRAP
	_SIGABRT   = C.SIGABRT
	_SIGBUS    = C.SIGBUS
	_SIGFPE    = C.SIGFPE
	_SIGKILL   = C.SIGKILL
	_SIGUSR1   = C.SIGUSR1
	_SIGSEGV   = C.SIGSEGV
	_SIGUSR2   = C.SIGUSR2
	_SIGPIPE   = C.SIGPIPE
	_SIGALRM   = C.SIGALRM
	_SIGTERM   = C.SIGTERM
	_SIGCHLD   = C.SIGCHLD
	_SIGCONT   = C.SIGCONT
	_SIGSTOP   = C.SIGSTOP
	_SIGTSTP   = C.SIGTSTP
	_SIGTTIN   = C.SIGTTIN
	_SIGTTOU   = C.SIGTTOU
	_SIGURG    = C.SIGURG
	_SIGXCPU   = C.SIGXCPU
	_SIGXFSZ   = C.SIGXFSZ
	_SIGVTALRM = C.SIGVTALRM
	_SIGPROF   = C.SIGPROF
	_SIGWINCH  = C.SIGWINCH
	_SIGIO     = C.SIGIO
	_SIGSYS    = C.SIGSYS

	_SIG_BLOCK   = C.SIG_BLOCK
	_SIG_UNBLOCK = C.SIG_UNBLOCK
	_SIG_SETMASK = C.SIG_SETMASK

	_ITIMER_REAL    = C.ITIMER_REAL
	_ITIMER_VIRTUAL = C.ITIMER_VIRTUAL
	_ITIMER_PROF    = C.ITIMER_PROF

	_CLOCK_REALTIME  = C.CLOCK_REALTIME
	_CLOCK_MONOTONIC = C.CLOCK_MONOTONIC

	__SC_PAGESIZE         = C._SC_PAGESIZE
	__SC_NPROCESSORS_ONLN = C._SC_NPROCESSORS_ONLN

	_PTHREAD_CREATE_DETACHED = C.PTHREAD_CREATE_DETACHED

	_O_RDONLY   = C.O_RDONLY
	_O_WRONLY   = C.O_WRONLY
	_O_NONBLOCK = C.O_NONBLOCK
	_O_TRUNC    = C.O_TRUNC
	_O_CREAT    = C.O_CREAT
	_O_CLOEXEC  = C.O_CLOEXEC

	_F_GETFL   = C.F_GETFL
	_F_SETFL   = C.F_SETFL
	_F_GETFD   = C.F_GETFD
	_F_SETFD   = C.F_SETFD
	_FD_CLOEXEC = C.FD_CLOEXEC

	_POLLIN   = C.POLLIN
	_POLLOUT  = C.POLLOUT
	_POLLHUP  = C.POLLHUP
	_POLLERR  = C.POLLERR
	_POLLNVAL = C.POLLNVAL
)

type semt C.sem_t

type sigset C.sigset_t

type siginfo C.siginfo_t

type sigactiont C.struct_sigaction

type timespec C.struct_timespec

type timeval C.struct_timeval

type itimerval C.struct_itimerval

type pthread C.pthread_t

type pthreadattr C.pthread_attr_t

type pollfd C.struct_pollfd
