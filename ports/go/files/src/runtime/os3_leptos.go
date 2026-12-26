// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// LeptOS: threads, semaphores, signals and the rest, through its C
// library (libc.so.2), on the model of the Solaris port (os3_solaris.go).

package runtime

import (
	"internal/abi"
	"internal/runtime/atomic"
	"unsafe"
)

// libc.so finds the program's main and posix_stack_size by name: main is
// in sys_leptos_amd64.s, and the main thread's stack is this big (the
// default, 16 KiB, is less than the 64 KiB rt0_go takes for g0).
//
//go:cgo_export_dynamic main
//go:cgo_export_dynamic runtime.posixStackSize posix_stack_size

var posixStackSize uintptr = 1 << 20

// The environment main was given (sys_leptos_amd64.s): libc.so may build
// argv apart from the strings the kernel left on the stack.
var leptosEnvp **byte

//go:cgo_import_dynamic libc___errno __errno "libc.so.2"
//go:cgo_import_dynamic libc_clock_gettime clock_gettime "libc.so.2"
//go:cgo_import_dynamic libc_exit _exit "libc.so.2"
//go:cgo_import_dynamic libc_getentropy getentropy "libc.so.2"
//go:cgo_import_dynamic libc_getpid getpid "libc.so.2"
//go:cgo_import_dynamic libc_kill kill "libc.so.2"
//go:cgo_import_dynamic libc_mmap mmap "libc.so.2"
//go:cgo_import_dynamic libc_munmap munmap "libc.so.2"
//go:cgo_import_dynamic libc_open open "libc.so.2"
//go:cgo_import_dynamic libc_close close "libc.so.2"
//go:cgo_import_dynamic libc_fcntl fcntl "libc.so.2"
//go:cgo_import_dynamic libc_pipe pipe "libc.so.2"
//go:cgo_import_dynamic libc_poll poll "libc.so.2"
//go:cgo_import_dynamic libc_posix_start_dyn posix_start_dyn "libc.so.2"
//go:cgo_import_dynamic libc_pthread_attr_destroy pthread_attr_destroy "libc.so.2"
//go:cgo_import_dynamic libc_pthread_attr_getstacksize pthread_attr_getstacksize "libc.so.2"
//go:cgo_import_dynamic libc_pthread_attr_init pthread_attr_init "libc.so.2"
//go:cgo_import_dynamic libc_pthread_attr_setdetachstate pthread_attr_setdetachstate "libc.so.2"
//go:cgo_import_dynamic libc_pthread_attr_setstacksize pthread_attr_setstacksize "libc.so.2"
//go:cgo_import_dynamic libc_pthread_create pthread_create "libc.so.2"
//go:cgo_import_dynamic libc_pthread_self pthread_self "libc.so.2"
//go:cgo_import_dynamic libc_pthread_kill pthread_kill "libc.so.2"
//go:cgo_import_dynamic libc_read read "libc.so.2"
//go:cgo_import_dynamic libc_sched_yield sched_yield "libc.so.2"
//go:cgo_import_dynamic libc_sem_init sem_init "libc.so.2"
//go:cgo_import_dynamic libc_sem_post sem_post "libc.so.2"
//go:cgo_import_dynamic libc_sem_timedwait sem_timedwait "libc.so.2"
//go:cgo_import_dynamic libc_sem_wait sem_wait "libc.so.2"
//go:cgo_import_dynamic libc_setitimer setitimer "libc.so.2"
//go:cgo_import_dynamic libc_sigaction sigaction "libc.so.2"
//go:cgo_import_dynamic libc_sigprocmask pthread_sigmask "libc.so.2"
//go:cgo_import_dynamic libc_sysconf sysconf "libc.so.2"
//go:cgo_import_dynamic libc_usleep usleep "libc.so.2"
//go:cgo_import_dynamic libc_write write "libc.so.2"
//go:cgo_import_dynamic libc_issetugid issetugid "libc.so.2"
//go:cgo_import_dynamic _ _ "libc.so.2"

//go:linkname libc___errno libc___errno
//go:linkname libc_clock_gettime libc_clock_gettime
//go:linkname libc_exit libc_exit
//go:linkname libc_getentropy libc_getentropy
//go:linkname libc_getpid libc_getpid
//go:linkname libc_kill libc_kill
//go:linkname libc_mmap libc_mmap
//go:linkname libc_munmap libc_munmap
//go:linkname libc_open libc_open
//go:linkname libc_close libc_close
//go:linkname libc_fcntl libc_fcntl
//go:linkname libc_pipe libc_pipe
//go:linkname libc_poll libc_poll
//go:linkname libc_posix_start_dyn libc_posix_start_dyn
//go:linkname libc_pthread_attr_destroy libc_pthread_attr_destroy
//go:linkname libc_pthread_attr_getstacksize libc_pthread_attr_getstacksize
//go:linkname libc_pthread_attr_init libc_pthread_attr_init
//go:linkname libc_pthread_attr_setdetachstate libc_pthread_attr_setdetachstate
//go:linkname libc_pthread_attr_setstacksize libc_pthread_attr_setstacksize
//go:linkname libc_pthread_create libc_pthread_create
//go:linkname libc_pthread_self libc_pthread_self
//go:linkname libc_pthread_kill libc_pthread_kill
//go:linkname libc_read libc_read
//go:linkname libc_sched_yield libc_sched_yield
//go:linkname libc_sem_init libc_sem_init
//go:linkname libc_sem_post libc_sem_post
//go:linkname libc_sem_timedwait libc_sem_timedwait
//go:linkname libc_sem_wait libc_sem_wait
//go:linkname libc_setitimer libc_setitimer
//go:linkname libc_sigaction libc_sigaction
//go:linkname libc_sigprocmask libc_sigprocmask
//go:linkname libc_sysconf libc_sysconf
//go:linkname libc_usleep libc_usleep
//go:linkname libc_write libc_write
//go:linkname libc_issetugid libc_issetugid

var (
	libc___errno,
	libc_clock_gettime,
	libc_exit,
	libc_getentropy,
	libc_getpid,
	libc_kill,
	libc_mmap,
	libc_munmap,
	libc_open,
	libc_close,
	libc_fcntl,
	libc_pipe,
	libc_poll,
	libc_posix_start_dyn,
	libc_pthread_attr_destroy,
	libc_pthread_attr_getstacksize,
	libc_pthread_attr_init,
	libc_pthread_attr_setdetachstate,
	libc_pthread_attr_setstacksize,
	libc_pthread_create,
	libc_pthread_self,
	libc_pthread_kill,
	libc_read,
	libc_sched_yield,
	libc_sem_init,
	libc_sem_post,
	libc_sem_timedwait,
	libc_sem_wait,
	libc_setitimer,
	libc_sigaction,
	libc_sigprocmask,
	libc_sysconf,
	libc_usleep,
	libc_write,
	libc_issetugid libcFunc
)

var sigset_all = ^sigset(0)

// The stack of a thread the runtime makes (its g0). LeptOS's default is
// 256 KiB; Go's own code needs little on g0, C calls a little more.
const threadStackSize = 256 << 10

func getPageSize() uintptr {
	n := int32(sysconf(__SC_PAGESIZE))
	if n <= 0 {
		return 0
	}
	return uintptr(n)
}

func getCPUCount() int32 {
	n := int32(sysconf(__SC_NPROCESSORS_ONLN))
	if n < 1 {
		return 1
	}
	return n
}

func osinit() {
	// Call miniterrno so that we can safely make system calls
	// before calling minit on m0.
	asmcgocall(unsafe.Pointer(abi.FuncPCABI0(miniterrno)), unsafe.Pointer(&libc___errno))

	numCPUStartup = getCPUCount()
	if physPageSize == 0 {
		physPageSize = getPageSize()
	}
}

func tstart_sysvicall(newm *m)

// May run with m.p==nil, so write barriers are not allowed.
//
//go:nowritebarrier
func newosproc(mp *m) {
	var (
		attr pthreadattr
		oset sigset
		tid  pthread
		ret  int32
		size uintptr
	)

	if pthread_attr_init(&attr) != 0 {
		throw("pthread_attr_init")
	}
	if pthread_attr_setstacksize(&attr, threadStackSize) != 0 {
		throw("pthread_attr_setstacksize")
	}
	if pthread_attr_getstacksize(&attr, &size) != 0 {
		throw("pthread_attr_getstacksize")
	}
	// tstart_sysvicall lays the stack out from its own SP and this size.
	mp.g0.stack.hi = size
	mp.g0.stack.lo = 0
	if pthread_attr_setdetachstate(&attr, _PTHREAD_CREATE_DETACHED) != 0 {
		throw("pthread_attr_setdetachstate")
	}

	// Disable signals during create, so that the new thread starts
	// with signals disabled. It will enable them in minit.
	sigprocmask(_SIG_SETMASK, &sigset_all, &oset)
	ret = retryOnEAGAIN(func() int32 {
		return pthread_create(&tid, &attr, abi.FuncPCABI0(tstart_sysvicall), unsafe.Pointer(mp))
	})
	sigprocmask(_SIG_SETMASK, &oset, nil)
	pthread_attr_destroy(&attr)
	if ret != 0 {
		print("runtime: failed to create new OS thread (have ", mcount(), " already; errno=", ret, ")\n")
		throw("newosproc")
	}
}

func exitThread(wait *atomic.Uint32) {
	// We should never reach exitThread on LeptOS because we let
	// libc clean up threads.
	throw("exitThread")
}

//go:nosplit
func readRandom(r []byte) int {
	n := 0
	for n < len(r) {
		k := len(r) - n
		if k > 256 { // getentropy's limit
			k = 256
		}
		if sysvicall2(&libc_getentropy, uintptr(unsafe.Pointer(&r[n])), uintptr(k)) != 0 {
			break
		}
		n += k
	}
	return n
}

func goenvs() {
	if leptosEnvp == nil {
		goenvs_unix()
		return
	}
	envp := unsafe.Pointer(leptosEnvp)
	n := 0
	for *(**byte)(add(envp, uintptr(n)*8)) != nil {
		n++
	}
	envs = make([]string, n)
	for i := 0; i < n; i++ {
		envs[i] = gostring(*(**byte)(add(envp, uintptr(i)*8)))
	}
}

// Called to initialize a new m (including the bootstrap m).
// Called on the parent thread (main thread in case of bootstrap), can allocate memory.
func mpreinit(mp *m) {
	mp.gsignal = malg(32 * 1024)
	mp.gsignal.m = mp
}

func miniterrno()

// Called to initialize a new m (including the bootstrap m).
// Called on the new thread, cannot allocate memory.
func minit() {
	asmcgocall(unsafe.Pointer(abi.FuncPCABI0(miniterrno)), unsafe.Pointer(&libc___errno))

	minitSignals()

	getg().m.procid = uint64(pthread_self())
}

// Called from dropm to undo the effect of an minit.
func unminit() {
	unminitSignals()
	getg().m.procid = 0
}

// Called from mexit, but not from dropm, to undo the effect of thread-owned
// resources in minit, semacreate, or elsewhere. Do not take locks after calling this.
//
// This always runs without a P, so //go:nowritebarrierrec is required.
//
//go:nowritebarrierrec
func mdestroy(mp *m) {
}

func sigtramp()

//go:nosplit
//go:nowritebarrierrec
func setsig(i uint32, fn uintptr) {
	var sa sigactiont

	sa.sa_flags = _SA_SIGINFO | _SA_RESTART
	sa.sa_mask = sigset_all
	if fn == abi.FuncPCABIInternal(sighandler) { // abi.FuncPCABIInternal(sighandler) matches the callers in signal_unix.go
		fn = abi.FuncPCABI0(sigtramp)
	}
	sa.sa_handler = fn
	sigaction(i, &sa, nil)
}

// LeptOS has no alternate signal stacks: sigtramp moves to the gsignal
// stack itself, so there is nothing to set.
//
//go:nosplit
//go:nowritebarrierrec
func setsigstack(i uint32) {
}

//go:nosplit
//go:nowritebarrierrec
func getsig(i uint32) uintptr {
	var sa sigactiont
	sigaction(i, nil, &sa)
	return sa.sa_handler
}

// stackt is sigaltstack's, which LeptOS does not have (see sigaltstack).
type stackt struct {
	ss_sp    *byte
	ss_size  uintptr
	ss_flags int32
}

// setSignalstackSP sets the ss_sp field of a stackt.
//
//go:nosplit
func setSignalstackSP(s *stackt, sp uintptr) {
	*(*uintptr)(unsafe.Pointer(&s.ss_sp)) = sp
}

// sigaltstack reports that there is no alternate stack, and sets none:
// sigtramp (sys_leptos_amd64.s) runs the handler on the thread's gsignal
// stack instead.
//
//go:nosplit
//go:nowritebarrierrec
func sigaltstack(ss *stackt, oss *stackt) {
	if oss != nil {
		*(*uintptr)(unsafe.Pointer(&oss.ss_sp)) = 0 // no write barrier
		oss.ss_size = 0
		oss.ss_flags = _SS_DISABLE
	}
}

//go:nosplit
//go:nowritebarrierrec
func sigaddset(mask *sigset, i int) {
	*mask |= 1 << (uint32(i) - 1)
}

func sigdelset(mask *sigset, i int) {
	*mask &^= 1 << (uint32(i) - 1)
}

//go:nosplit
func setNonblock(fd int32) {
	flags, _ := fcntl(fd, _F_GETFL, 0)
	if flags != -1 {
		fcntl(fd, _F_SETFL, flags|_O_NONBLOCK)
	}
}

func setProcessCPUProfiler(hz int32) {
	setProcessCPUProfilerTimer(hz)
}

func setThreadCPUProfiler(hz int32) {
	setThreadCPUProfilerHz(hz)
}

//go:nosplit
func validSIGPROF(mp *m, c *sigctxt) bool {
	return true
}

//go:nosplit
func semacreate(mp *m) {
	if mp.waitsema != 0 {
		return
	}
	// The semaphore lives in the m, which never moves.
	sem := &mp.sem
	if sem_init(sem, 0, 0) != 0 {
		throw("sem_init")
	}
	mp.waitsema = uintptr(unsafe.Pointer(sem))
}

//go:nosplit
func semasleep(ns int64) int32 {
	mp := getg().m
	if ns >= 0 {
		// sem_timedwait takes a CLOCK_REALTIME deadline.
		var now mts
		sysvicall2(&libc_clock_gettime, _CLOCK_REALTIME, uintptr(unsafe.Pointer(&now)))
		t := now.tv_sec*1e9 + now.tv_nsec + ns
		mp.ts.tv_sec = t / 1e9
		mp.ts.tv_nsec = t % 1e9

		mp.libcall.fn = uintptr(unsafe.Pointer(&libc_sem_timedwait))
		mp.libcall.n = 2
		mp.scratch = mscratch{}
		mp.scratch.v[0] = mp.waitsema
		mp.scratch.v[1] = uintptr(unsafe.Pointer(&mp.ts))
		mp.libcall.args = uintptr(unsafe.Pointer(&mp.scratch))
		asmcgocall(unsafe.Pointer(&asmsysvicall6x), unsafe.Pointer(&mp.libcall))
		if mp.libcall.r1 != 0 {
			e := mp.libcall.err
			if e == _ETIMEDOUT || e == _EAGAIN || e == _EINTR {
				return -1
			}
			throw("sem_timedwait")
		}
		return 0
	}
	for {
		mp.libcall.fn = uintptr(unsafe.Pointer(&libc_sem_wait))
		mp.libcall.n = 1
		mp.scratch = mscratch{}
		mp.scratch.v[0] = mp.waitsema
		mp.libcall.args = uintptr(unsafe.Pointer(&mp.scratch))
		asmcgocall(unsafe.Pointer(&asmsysvicall6x), unsafe.Pointer(&mp.libcall))
		if mp.libcall.r1 == 0 {
			break
		}
		if mp.libcall.err == _EINTR {
			continue
		}
		throw("sem_wait")
	}
	return 0
}

//go:nosplit
func semawakeup(mp *m) {
	if sem_post((*semt)(unsafe.Pointer(mp.waitsema))) != 0 {
		throw("sem_post")
	}
}

//go:nosplit
func closefd(fd int32) int32 {
	return int32(sysvicall1(&libc_close, uintptr(fd)))
}

//go:nosplit
func exit(r int32) {
	sysvicall1(&libc_exit, uintptr(r))
}

//go:nosplit
func mmap(addr unsafe.Pointer, n uintptr, prot, flags, fd int32, off uint32) (unsafe.Pointer, int) {
	p, err := doMmap(uintptr(addr), n, uintptr(prot), uintptr(flags), uintptr(fd), uintptr(off))
	if p == ^uintptr(0) {
		return nil, int(err)
	}
	return unsafe.Pointer(p), 0
}

//go:nosplit
//go:cgo_unsafe_args
func doMmap(addr, n, prot, flags, fd, off uintptr) (uintptr, uintptr) {
	var libcall libcall
	libcall.fn = uintptr(unsafe.Pointer(&libc_mmap))
	libcall.n = 6
	libcall.args = uintptr(noescape(unsafe.Pointer(&addr)))
	asmcgocall(unsafe.Pointer(&asmsysvicall6x), unsafe.Pointer(&libcall))
	return libcall.r1, libcall.err
}

//go:nosplit
func munmap(addr unsafe.Pointer, n uintptr) int32 {
	return int32(sysvicall2(&libc_munmap, uintptr(addr), uintptr(n)))
}

//go:nosplit
func nanotime1() int64 {
	var ts mts
	sysvicall2(&libc_clock_gettime, _CLOCK_MONOTONIC, uintptr(unsafe.Pointer(&ts)))
	return ts.tv_sec*1e9 + ts.tv_nsec
}

//go:nosplit
func open(path *byte, mode, perm int32) int32 {
	return int32(sysvicall3(&libc_open, uintptr(unsafe.Pointer(path)), uintptr(mode), uintptr(perm)))
}

func pthread_attr_destroy(attr *pthreadattr) int32 {
	return int32(sysvicall1(&libc_pthread_attr_destroy, uintptr(unsafe.Pointer(attr))))
}

func pthread_attr_getstacksize(attr *pthreadattr, size *uintptr) int32 {
	return int32(sysvicall2(&libc_pthread_attr_getstacksize, uintptr(unsafe.Pointer(attr)), uintptr(unsafe.Pointer(size))))
}

func pthread_attr_init(attr *pthreadattr) int32 {
	return int32(sysvicall1(&libc_pthread_attr_init, uintptr(unsafe.Pointer(attr))))
}

func pthread_attr_setdetachstate(attr *pthreadattr, state int32) int32 {
	return int32(sysvicall2(&libc_pthread_attr_setdetachstate, uintptr(unsafe.Pointer(attr)), uintptr(state)))
}

func pthread_attr_setstacksize(attr *pthreadattr, size uintptr) int32 {
	return int32(sysvicall2(&libc_pthread_attr_setstacksize, uintptr(unsafe.Pointer(attr)), size))
}

func pthread_create(thread *pthread, attr *pthreadattr, fn uintptr, arg unsafe.Pointer) int32 {
	return int32(sysvicall4(&libc_pthread_create, uintptr(unsafe.Pointer(thread)), uintptr(unsafe.Pointer(attr)), uintptr(fn), uintptr(arg)))
}

func pthread_self() pthread {
	return pthread(sysvicall0(&libc_pthread_self))
}

func signalM(mp *m, sig int) {
	sysvicall2(&libc_pthread_kill, uintptr(pthread(mp.procid)), uintptr(sig))
}

//go:nosplit
//go:nowritebarrierrec
func raise(sig uint32) /* int32 */ {
	sysvicall2(&libc_pthread_kill, sysvicall0(&libc_pthread_self), uintptr(sig))
}

func raiseproc(sig uint32) /* int32 */ {
	pid := sysvicall0(&libc_getpid)
	sysvicall2(&libc_kill, pid, uintptr(sig))
}

//go:nosplit
func read(fd int32, buf unsafe.Pointer, nbyte int32) int32 {
	r1, err := sysvicall3Err(&libc_read, uintptr(fd), uintptr(buf), uintptr(nbyte))
	if c := int32(r1); c >= 0 {
		return c
	}
	return -int32(err)
}

//go:nosplit
func sem_init(sem *semt, pshared int32, value uint32) int32 {
	return int32(sysvicall3(&libc_sem_init, uintptr(unsafe.Pointer(sem)), uintptr(pshared), uintptr(value)))
}

//go:nosplit
func sem_post(sem *semt) int32 {
	return int32(sysvicall1(&libc_sem_post, uintptr(unsafe.Pointer(sem))))
}

func setitimer(which int32, value *itimerval, ovalue *itimerval) /* int32 */ {
	sysvicall3(&libc_setitimer, uintptr(which), uintptr(unsafe.Pointer(value)), uintptr(unsafe.Pointer(ovalue)))
}

//go:nosplit
//go:nowritebarrierrec
func sigaction(sig uint32, act *sigactiont, oact *sigactiont) /* int32 */ {
	sysvicall3(&libc_sigaction, uintptr(sig), uintptr(unsafe.Pointer(act)), uintptr(unsafe.Pointer(oact)))
}

//go:nosplit
//go:nowritebarrierrec
func sigprocmask(how int32, set *sigset, oset *sigset) /* int32 */ {
	sysvicall3(&libc_sigprocmask, uintptr(how), uintptr(unsafe.Pointer(set)), uintptr(unsafe.Pointer(oset)))
}

func sysconf(name int32) int64 {
	return int64(sysvicall1(&libc_sysconf, uintptr(name)))
}

func usleep1(usec uint32)

//go:nosplit
func usleep_no_g(µs uint32) {
	usleep1(µs)
}

//go:nosplit
func usleep(µs uint32) {
	usleep1(µs)
}

func walltime() (sec int64, nsec int32) {
	var ts mts
	sysvicall2(&libc_clock_gettime, _CLOCK_REALTIME, uintptr(unsafe.Pointer(&ts)))
	return ts.tv_sec, int32(ts.tv_nsec)
}

//go:nosplit
func write1(fd uintptr, buf unsafe.Pointer, nbyte int32) int32 {
	r1, err := sysvicall3Err(&libc_write, fd, uintptr(buf), uintptr(nbyte))
	if c := int32(r1); c >= 0 {
		return c
	}
	return -int32(err)
}

// pipe makes a pipe (LeptOS has no pipe2).
//
//go:nosplit
func pipe() (r, w int32, errno int32) {
	var p [2]int32
	_, e := sysvicall1Err(&libc_pipe, uintptr(noescape(unsafe.Pointer(&p))))
	if e != 0 {
		return -1, -1, int32(e)
	}
	return p[0], p[1], 0
}

//go:nosplit
func fcntl(fd, cmd, arg int32) (ret int32, errno int32) {
	r1, err := sysvicall3Err(&libc_fcntl, uintptr(fd), uintptr(cmd), uintptr(arg))
	return int32(r1), int32(err)
}

func osyield1()

//go:nosplit
func osyield_no_g() {
	osyield1()
}

//go:nosplit
func osyield() {
	sysvicall0(&libc_sched_yield)
}

// sigPerThreadSyscall is only used on linux, so we assign a bogus signal
// number.
const sigPerThreadSyscall = 1 << 31

//go:nosplit
func runPerThreadSyscall() {
	throw("runPerThreadSyscall only valid on linux")
}

//go:nowritebarrierrec
//go:nosplit
func libpreinit() {}

//go:nowritebarrierrec
//go:nosplit
func newosproc0(stacksize uintptr, fn unsafe.Pointer) {
	throw("bad newosproc0")
}
