// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build leptos && leptoshost

// The host test build (ports/go/test): this port's runtime on Linux, on
// glibc through a libc.so.2 that names it. These are glibc's and Linux's
// values and layouts, where defs_leptos_amd64.go has LeptOS's; the
// constants are what cgo -godefs makes of defs_leptos.go against glibc.

package runtime

import "unsafe"

const (
	_EINTR       = 0x4
	_EBADF       = 0x9
	_EFAULT      = 0xe
	_EAGAIN      = 0xb
	_ENOMEM      = 0xc
	_ETIMEDOUT   = 0x6e
	_EWOULDBLOCK = 0xb
	_EINPROGRESS = 0x73

	_PROT_NONE  = 0x0
	_PROT_READ  = 0x1
	_PROT_WRITE = 0x2
	_PROT_EXEC  = 0x4

	_MAP_ANON    = 0x20
	_MAP_PRIVATE = 0x2
	_MAP_FIXED   = 0x10

	_SA_SIGINFO = 0x4
	_SA_RESTART = 0x10000000
	_SA_ONSTACK = 0x8000000

	_SIGHUP    = 0x1
	_SIGINT    = 0x2
	_SIGQUIT   = 0x3
	_SIGILL    = 0x4
	_SIGTRAP   = 0x5
	_SIGABRT   = 0x6
	_SIGBUS    = 0x7
	_SIGFPE    = 0x8
	_SIGKILL   = 0x9
	_SIGUSR1   = 0xa
	_SIGSEGV   = 0xb
	_SIGUSR2   = 0xc
	_SIGPIPE   = 0xd
	_SIGALRM   = 0xe
	_SIGTERM   = 0xf
	_SIGCHLD   = 0x11
	_SIGCONT   = 0x12
	_SIGSTOP   = 0x13
	_SIGTSTP   = 0x14
	_SIGTTIN   = 0x15
	_SIGTTOU   = 0x16
	_SIGURG    = 0x17
	_SIGXCPU   = 0x18
	_SIGXFSZ   = 0x19
	_SIGVTALRM = 0x1a
	_SIGPROF   = 0x1b
	_SIGWINCH  = 0x1c
	_SIGIO     = 0x1d
	_SIGSYS    = 0x1f

	_SIG_BLOCK   = 0x0
	_SIG_UNBLOCK = 0x1
	_SIG_SETMASK = 0x2

	_ITIMER_REAL    = 0x0
	_ITIMER_VIRTUAL = 0x1
	_ITIMER_PROF    = 0x2

	_CLOCK_REALTIME  = 0x0
	_CLOCK_MONOTONIC = 0x1

	__SC_PAGESIZE         = 0x1e
	__SC_NPROCESSORS_ONLN = 0x54

	_PTHREAD_CREATE_DETACHED = 0x1

	_O_RDONLY   = 0x0
	_O_WRONLY   = 0x1
	_O_NONBLOCK = 0x800
	_O_TRUNC    = 0x200
	_O_CREAT    = 0x40
	_O_CLOEXEC  = 0x80000

	_F_GETFL = 0x3
	_F_SETFL = 0x4
	_F_GETFD = 0x1

	_POLLIN   = 0x1
	_POLLOUT  = 0x4
	_POLLHUP  = 0x10
	_POLLERR  = 0x8
	_POLLNVAL = 0x20

	_SI_USER     = 0x0
	_SI_KERNEL   = 0x80
	_SEGV_MAPERR = 0x1
	_SEGV_ACCERR = 0x2
	_BUS_ADRERR  = 0x2
	_FPE_INTDIV  = 0x1
	_FPE_INTOVF  = 0x2

	_SS_DISABLE = 0x2
	_NSIG       = 0x41
)

// sem_t, pthread_attr_t: glibc's sizes; the runtime looks at neither.
type semt struct {
	_ [32]byte
}

type pthreadattr struct {
	_ [56]byte
}

// sigset is the first word of glibc's sigset_t: Linux's 64 signals, which
// is all rt_sigprocmask reads and writes.
type sigset uint64

type siginfo struct {
	si_signo int32
	si_errno int32
	si_code  int32
	_        [4]byte
	si_addr  uint64 // the start of a union: si_addr for faults
	_        [128 - 24]byte
}

// glibc's struct sigaction: its sa_mask is 1024 bits.
type sigactiont struct {
	sa_handler  uintptr
	sa_mask     sigset
	_           [15]uint64
	sa_flags    int32
	_           [4]byte
	sa_restorer uintptr
}

// Linux's ucontext, with struct sigcontext as its uc_mcontext.
type sigcontext struct {
	r8, r9, r10, r11, r12, r13, r14, r15 uint64
	rdi, rsi, rbp, rbx, rdx, rax, rcx    uint64
	rsp, rip, eflags                     uint64
	cs, gs, fs, __pad0                   uint16
	err, trapno, oldmask, cr2            uint64
	fpstate                              uint64
	__reserved1                          [8]uint64
}

type ucontext struct {
	uc_flags    uint64
	uc_link     uint64
	uc_stack    [24]byte
	uc_mcontext sigcontext
}

type timespec struct {
	tv_sec  int64
	tv_nsec int64
}

//go:nosplit
func (ts *timespec) setNsec(ns int64) {
	ts.tv_sec = ns / 1e9
	ts.tv_nsec = ns % 1e9
}

type timeval struct {
	tv_sec  int64
	tv_usec int64
}

func (tv *timeval) set_usec(x int32) {
	tv.tv_usec = int64(x)
}

type itimerval struct {
	it_interval timeval
	it_value    timeval
}

type pthread uintptr

type pollfd struct {
	fd      int32
	events  int16
	revents int16
}

var _ = unsafe.Sizeof(semt{})
