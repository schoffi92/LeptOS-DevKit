// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build leptos

// Package unix on LeptOS (ports/micro): what micro's packages use of it
// (x/term, tcell, go-isatty, creack/pty), on LeptOS's C library as Go's
// port calls it (sysvicall6, as on Solaris). The types and constants are
// in ztypes_leptos_amd64.go, made from LeptOS's headers.
//
// LeptOS has no TCGETS or TCSETS ioctls: the termios "requests" below are
// this package's own, and IoctlGetTermios and IoctlSetTermios call
// tcgetattr and tcsetattr.
package unix

import (
	"syscall"
	"unsafe"
)

//go:cgo_import_dynamic libc_ioctl ioctl "libc.so.2"
//go:cgo_import_dynamic libc_tcgetattr tcgetattr "libc.so.2"
//go:cgo_import_dynamic libc_tcsetattr tcsetattr "libc.so.2"
//go:cgo_import_dynamic libc_openpty openpty "libc.so.2"

//go:linkname procIoctl libc_ioctl
//go:linkname procTcgetattr libc_tcgetattr
//go:linkname procTcsetattr libc_tcsetattr
//go:linkname procOpenpty libc_openpty

var (
	procIoctl,
	procTcgetattr,
	procTcsetattr,
	procOpenpty uintptr
)

// Implemented in asm_leptos_amd64.s, as syscall's sysvicall6.
func sysvicall6(trap, nargs, a1, a2, a3, a4, a5, a6 uintptr) (r1, r2 uintptr, err syscall.Errno)

type Errno = syscall.Errno

const (
	ENOTTY = syscall.ENOTTY
	EINVAL = syscall.EINVAL
	EINTR  = syscall.EINTR
	EAGAIN = syscall.EAGAIN
)

// The termios requests: tcgetattr, and tcsetattr's three actions.
const (
	TCGETS  = 0x5401
	TCSETS  = 0x5402
	TCSETSW = 0x5403
	TCSETSF = 0x5404
)

func errnoErr(e syscall.Errno) error {
	if e == 0 {
		return nil
	}
	return e
}

func ioctlPtr(fd int, req uint, arg unsafe.Pointer) error {
	_, _, e := sysvicall6(uintptr(unsafe.Pointer(&procIoctl)), 3, uintptr(fd), uintptr(req), uintptr(arg), 0, 0, 0)
	return errnoErr(e)
}

func IoctlGetTermios(fd int, req uint) (*Termios, error) {
	if req != TCGETS {
		return nil, ENOTTY
	}
	var t Termios
	_, _, e := sysvicall6(uintptr(unsafe.Pointer(&procTcgetattr)), 2, uintptr(fd), uintptr(unsafe.Pointer(&t)), 0, 0, 0, 0)
	if e != 0 {
		return nil, e
	}
	return &t, nil
}

func IoctlSetTermios(fd int, req uint, value *Termios) error {
	var when uintptr
	switch req {
	case TCSETS:
		when = TCSANOW
	case TCSETSW:
		when = TCSADRAIN
	case TCSETSF:
		when = TCSAFLUSH
	default:
		return ENOTTY
	}
	_, _, e := sysvicall6(uintptr(unsafe.Pointer(&procTcsetattr)), 3, uintptr(fd), when, uintptr(unsafe.Pointer(value)), 0, 0, 0)
	return errnoErr(e)
}

func IoctlGetWinsize(fd int, req uint) (*Winsize, error) {
	var w Winsize
	if err := ioctlPtr(fd, req, unsafe.Pointer(&w)); err != nil {
		return nil, err
	}
	return &w, nil
}

func IoctlSetWinsize(fd int, req uint, value *Winsize) error {
	return ioctlPtr(fd, req, unsafe.Pointer(value))
}

func IoctlGetInt(fd int, req uint) (int, error) {
	var v int32
	err := ioctlPtr(fd, req, unsafe.Pointer(&v))
	return int(v), err
}

func IoctlSetPointerInt(fd int, req uint, value int) error {
	v := int32(value)
	return ioctlPtr(fd, req, unsafe.Pointer(&v))
}

// Openpty opens a pseudo-terminal: its controlling end and the terminal
// end. LeptOS's have no names (no ptsname).
func Openpty() (pty, tty int, err error) {
	var fds [2]int32
	_, _, e := sysvicall6(uintptr(unsafe.Pointer(&procOpenpty)), 5,
		uintptr(unsafe.Pointer(&fds[0])), uintptr(unsafe.Pointer(&fds[1])), 0, 0, 0, 0)
	if e != 0 {
		return -1, -1, e
	}
	return int(fds[0]), int(fds[1]), nil
}

func Read(fd int, p []byte) (n int, err error)  { return syscall.Read(fd, p) }
func Write(fd int, p []byte) (n int, err error) { return syscall.Write(fd, p) }
func Close(fd int) (err error)                  { return syscall.Close(fd) }
func Getpid() (pid int)                         { return syscall.Getpid() }
func Kill(pid int, sig syscall.Signal) error    { return syscall.Kill(pid, sig) }
func SetNonblock(fd int, nonblocking bool) error {
	return syscall.SetNonblock(fd, nonblocking)
}
