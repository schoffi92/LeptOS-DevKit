// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Reading directories on LeptOS: its C library has opendir (by path) and
// readdir, and no getdents or fdopendir; so this is dir_darwin.go with the
// directory opened again by the File's name.

package os

import (
	"errors"
	"io"
	"runtime"
	"syscall"
	"unsafe"
)

// Auxiliary information if the File describes a directory
type dirInfo struct {
	dir uintptr // Pointer to DIR structure from dirent.h
}

func (d *dirInfo) close() {
	if d.dir == 0 {
		return
	}
	closedir(d.dir)
	d.dir = 0
}

func (f *File) readdir(n int, mode readdirMode) (names []string, dirents []DirEntry, infos []FileInfo, err error) {
	// If this file has no dirinfo, create one.
	var d *dirInfo
	for {
		d = f.dirinfo.Load()
		if d != nil {
			break
		}
		var st syscall.Stat_t
		if err := f.pfd.Fstat(&st); err != nil {
			return nil, nil, nil, &PathError{Op: "fstat", Path: f.name, Err: err}
		}
		if st.Mode&syscall.S_IFMT != syscall.S_IFDIR {
			return nil, nil, nil, &PathError{Op: "readdirent", Path: f.name, Err: syscall.ENOTDIR}
		}
		dir, errno := opendir(f.dirName())
		if errno != nil {
			return nil, nil, nil, &PathError{Op: "opendir", Path: f.name, Err: errno}
		}
		d = &dirInfo{dir: dir}
		if f.dirinfo.CompareAndSwap(nil, d) {
			break
		}
		// We lost the race: try again.
		d.close()
	}

	size := n
	if size <= 0 {
		size = 100
		n = -1
	}

	for len(names)+len(dirents)+len(infos) < size || n == -1 {
		dirent, errno := readdir(d.dir)
		if errno != nil {
			if errno == syscall.EINTR {
				continue
			}
			return names, dirents, infos, &PathError{Op: "readdir", Path: f.name, Err: errno}
		}
		if dirent == nil { // EOF
			break
		}
		name := (*[len(syscall.Dirent{}.Name)]byte)(unsafe.Pointer(&dirent.Name))[:]
		for i, c := range name {
			if c == 0 {
				name = name[:i]
				break
			}
		}
		typ := dirent.Type
		// Check for useless names before allocating a string.
		if string(name) == "." || string(name) == ".." {
			continue
		}
		if mode == readdirName {
			names = append(names, string(name))
		} else if mode == readdirDirEntry {
			de, err := newUnixDirent(f, string(name), dtToType(typ))
			if IsNotExist(err) {
				// File disappeared between readdir and stat.
				// Treat as if it didn't exist.
				continue
			}
			if errors.Is(err, syscall.EBADF) {
				continue
			}
			if err != nil {
				return nil, dirents, nil, err
			}
			dirents = append(dirents, de)
		} else {
			info, err := f.lstatat(string(name))
			if IsNotExist(err) {
				// File disappeared between readdir + stat.
				// Treat as if it didn't exist.
				continue
			}
			if err != nil {
				return nil, nil, infos, err
			}
			infos = append(infos, info)
		}
		runtime.KeepAlive(f)
	}

	if n > 0 && len(names)+len(dirents)+len(infos) == 0 {
		return nil, nil, nil, io.EOF
	}
	return names, dirents, infos, nil
}

// dirName is the name to open f's directory again by, or to change its
// mode or owner or to go to it by: absolute, as newFile made it (the
// working directory may have changed since).
func (f *File) dirName() string {
	if f.absName != "" {
		return f.absName
	}
	return f.name
}

func init() {
	byName = (*File).dirName
}

// dtToType: LeptOS's d_type is DT_DIR, DT_REG or DT_UNKNOWN (for which
// newUnixDirent stats the file).
func dtToType(typ uint8) FileMode {
	switch typ {
	case syscall.DT_DIR:
		return ModeDir
	case syscall.DT_REG:
		return 0
	}
	return ^FileMode(0)
}

// Implemented in syscall/syscall_leptos.go.

//go:linkname opendir syscall.leptosOpendir
func opendir(path string) (dir uintptr, err error)

//go:linkname closedir syscall.leptosClosedir
func closedir(dir uintptr) (err error)

//go:linkname readdir syscall.leptosReaddir
func readdir(dir uintptr) (entry *syscall.Dirent, err error)
