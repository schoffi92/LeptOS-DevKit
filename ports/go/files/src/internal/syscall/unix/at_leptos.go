// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// LeptOS's C library has no *at functions. These do what they can with
// the path ones: a path that is absolute, or relative to AT_FDCWD. A path
// relative to another directory descriptor fails with ENOSYS (package os
// uses its no-openat code on LeptOS, so os.Root is the only one to see it).

package unix

import (
	"syscall"
	_ "unsafe" // for go:linkname
)

const (
	AT_EACCESS          = 0x1
	AT_FDCWD            = syscall.AT_FDCWD
	AT_REMOVEDIR        = syscall.AT_REMOVEDIR
	AT_SYMLINK_NOFOLLOW = syscall.AT_SYMLINK_NOFOLLOW

	UTIME_OMIT = utimeOmit // utimeomit_leptos*.go
)

func atPath(dirfd int, path string) error {
	if dirfd == AT_FDCWD || (len(path) > 0 && path[0] == '/') {
		return nil
	}
	return syscall.ENOSYS
}

func faccessat(dirfd int, path string, mode uint32, flags int) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	if flags&AT_EACCESS != 0 {
		// No effective-ID access check: let the callers fall back to
		// the permission bits, as on Android.
		return syscall.ENOSYS
	}
	return syscall.Access(path, mode)
}

func Unlinkat(dirfd int, path string, flags int) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	if flags&AT_REMOVEDIR != 0 {
		return syscall.Rmdir(path)
	}
	return syscall.Unlink(path)
}

func Openat(dirfd int, path string, flags int, perm uint32) (int, error) {
	if err := atPath(dirfd, path); err != nil {
		return 0, err
	}
	return syscall.Open(path, flags, perm)
}

func Fstatat(dirfd int, path string, stat *syscall.Stat_t, flags int) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	if flags&AT_SYMLINK_NOFOLLOW != 0 {
		return syscall.Lstat(path, stat)
	}
	return syscall.Stat(path, stat)
}

func Readlinkat(dirfd int, path string, buf []byte) (int, error) {
	if err := atPath(dirfd, path); err != nil {
		return 0, err
	}
	return syscall.Readlink(path, buf)
}

func Mkdirat(dirfd int, path string, mode uint32) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	return syscall.Mkdir(path, mode)
}

func Fchmodat(dirfd int, path string, mode uint32, flags int) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	return syscall.Chmod(path, mode)
}

func Fchownat(dirfd int, path string, uid, gid int, flags int) error {
	if err := atPath(dirfd, path); err != nil {
		return err
	}
	if flags&AT_SYMLINK_NOFOLLOW != 0 {
		return syscall.Lchown(path, uid, gid)
	}
	return syscall.Chown(path, uid, gid)
}

func Renameat(olddirfd int, oldpath string, newdirfd int, newpath string) error {
	if err := atPath(olddirfd, oldpath); err != nil {
		return err
	}
	if err := atPath(newdirfd, newpath); err != nil {
		return err
	}
	return syscall.Rename(oldpath, newpath)
}

func Linkat(olddirfd int, oldpath string, newdirfd int, newpath string, flag int) error {
	if err := atPath(olddirfd, oldpath); err != nil {
		return err
	}
	if err := atPath(newdirfd, newpath); err != nil {
		return err
	}
	return syscall.Link(oldpath, newpath)
}

func Symlinkat(oldpath string, newdirfd int, newpath string) error {
	if err := atPath(newdirfd, newpath); err != nil {
		return err
	}
	return syscall.Symlink(oldpath, newpath)
}

// Implemented as sysvicall6 in runtime/syscall_leptos.go (asm_leptos.s).
func syscall6(trap, nargs, a1, a2, a3, a4, a5, a6 uintptr) (r1, r2 uintptr, err syscall.Errno)

// Implemented as rawsysvicall6 in runtime/syscall_leptos.go (asm_leptos.s).
func rawSyscall6(trap, nargs, a1, a2, a3, a4, a5, a6 uintptr) (r1, r2 uintptr, err syscall.Errno)
