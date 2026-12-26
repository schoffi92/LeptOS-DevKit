// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package runtime

import (
	"internal/runtime/atomic"
	"unsafe"
)

// LeptOS's mmap gives real, zeroed pages at once: there is no reserving
// of address space without memory behind it, and one call gives at most
// 256 MiB. It maps at the address it is given, though, wherever nothing
// is mapped yet (sbrk relies on that).
//
// So reserving is only bookkeeping here: sysReserve hands out addresses
// (the one asked for, or the next ones from a region of the address space
// only the runtime uses), and sysMap maps the pages when the runtime
// starts to use them. The runtime reserves much more than it uses (the
// page allocator's summaries alone are hundreds of megabytes of address
// space), so this is what keeps a small program small.
//
// The address map: the program at 4 MiB, the C heap at 16 TiB, mmap(0)
// at 32 TiB (libraries), ld.so at 127 TiB, the stack below 128 TiB. All
// the runtime's reservations, its heap arenas among them, are from 64 TiB
// up: its arena hints (randomized, anywhere in the address space) are
// taken only there, as nothing else maps there.
const (
	leptosReserveBase = 0x400000000000
	leptosReserveEnd  = 0x7e0000000000
	leptosMmapMax     = 256 << 20 // per mmap call
)

var leptosReserveNext uintptr = leptosReserveBase

// leptosReserve takes n bytes of the runtime's own region of the address
// space (rounded up to 64 KiB).
//
//go:nosplit
func leptosReserve(n uintptr) unsafe.Pointer {
	n = alignUp(n, 64<<10)
	end := atomic.Xadduintptr(&leptosReserveNext, n)
	if end > leptosReserveEnd {
		return nil
	}
	return unsafe.Pointer(end - n)
}

// leptosMap maps n bytes at v, in pieces mmap allows.
//
//go:nosplit
func leptosMap(v unsafe.Pointer, n uintptr) int {
	for off := uintptr(0); off < n; off += leptosMmapMax {
		k := n - off
		if k > leptosMmapMax {
			k = leptosMmapMax
		}
		want := unsafe.Pointer(uintptr(v) + off)
		p, err := mmap(want, k, _PROT_READ|_PROT_WRITE, _MAP_ANON|_MAP_FIXED|_MAP_PRIVATE, -1, 0)
		if err != 0 {
			return err
		}
		if p != want {
			munmap(p, k)
			return _ENOMEM
		}
	}
	return 0
}

// Don't split the stack as this function may be invoked without a valid G,
// which prevents us from allocating more stack.
//
//go:nosplit
func sysAllocOS(n uintptr, _ string) unsafe.Pointer {
	v := leptosReserve(n)
	if v == nil {
		return nil
	}
	if leptosMap(v, n) != 0 {
		return nil
	}
	return v
}

// The pages stay: LeptOS has no madvise, and unmapping part of a mapping
// may not give the memory back.
func sysUnusedOS(v unsafe.Pointer, n uintptr) {
}

func sysUsedOS(v unsafe.Pointer, n uintptr) {
}

func sysHugePageOS(v unsafe.Pointer, n uintptr) {
}

func sysNoHugePageOS(v unsafe.Pointer, n uintptr) {
}

func sysHugePageCollapseOS(v unsafe.Pointer, n uintptr) {
}

// Don't split the stack as this function may be invoked without a valid G,
// which prevents us from allocating more stack.
//
//go:nosplit
func sysFreeOS(v unsafe.Pointer, n uintptr) {
	// Pages only reserved were never mapped; munmap fails for them,
	// which does no harm.
	munmap(v, n)
}

// Pages cannot be made inaccessible on LeptOS (they are always readable).
func sysFaultOS(v unsafe.Pointer, n uintptr) {
}

func sysReserveOS(v unsafe.Pointer, n uintptr, _ string) unsafe.Pointer {
	// A hint is honoured if it is in the runtime's region and nothing was
	// handed out there yet (the next arena after the last, typically).
	// Elsewhere the address may be the C heap's or a library's: the
	// runtime gets other addresses, and tries its next hint.
	if p := uintptr(v); p >= leptosReserveBase && p < leptosReserveEnd && n <= leptosReserveEnd-p {
		end := alignUp(p+n, 64<<10)
		for {
			next := atomic.Loaduintptr(&leptosReserveNext)
			if p < next {
				break
			}
			if atomic.Casuintptr(&leptosReserveNext, next, end) {
				return v
			}
		}
	}
	return leptosReserve(n)
}

func sysMapOS(v unsafe.Pointer, n uintptr, _ string) {
	err := leptosMap(v, n)
	if err == _ENOMEM {
		throw("runtime: out of memory")
	}
	if err != 0 {
		print("runtime: mmap(", v, ", ", n, ") failed: ", err, "\n")
		throw("runtime: cannot map pages in arena address space")
	}
}

func needZeroAfterSysUnusedOS() bool {
	return true
}
