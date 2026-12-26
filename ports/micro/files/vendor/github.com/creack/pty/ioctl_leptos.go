//go:build leptos

package pty

// LeptOS (ports/micro): ioctl from the C library, as on Solaris.

import (
	"syscall"
	"unsafe"

	"golang.org/x/sys/unix"
)

const (
	TIOCGWINSZ = syscall.TIOCGWINSZ
	TIOCSWINSZ = syscall.TIOCSWINSZ
)

func ioctl(fd, cmd, ptr uintptr) error {
	switch cmd {
	case TIOCGWINSZ, TIOCSWINSZ:
		return unix.IoctlSetWinsize(int(fd), uint(cmd), (*unix.Winsize)(unsafe.Pointer(ptr)))
	}
	return syscall.ENOTTY
}
