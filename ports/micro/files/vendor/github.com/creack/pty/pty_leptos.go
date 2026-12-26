//go:build leptos

package pty

// LeptOS (ports/micro): openpty from the C library. The ends have no
// names; the terminal end gets the name "pty" for os.File.

import (
	"os"
	"syscall"

	"golang.org/x/sys/unix"
)

func open() (pty, tty *os.File, err error) {
	p, t, err := unix.Openpty()
	if err != nil {
		return nil, nil, err
	}
	syscall.CloseOnExec(p)
	syscall.CloseOnExec(t)
	return os.NewFile(uintptr(p), "ptmx"), os.NewFile(uintptr(t), "pty"), nil
}
