// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "textflag.h"

// The program's entry, as LeptOS's crt1.o has it: libc.so's
// posix_start_dyn sets the C library up, then calls main (in
// sys_leptos_amd64.s) on a stack of the size posix_stack_size gives.
// ld.so's registers pass through; a Go program has no init or fini arrays.
TEXT _rt0_amd64_leptos(SB),NOSPLIT|NOFRAME,$0
	XORL	BP, BP
	SUBQ	$8, SP
	PUSHQ	DX			// ld.so's fini function: the 7th argument
	XORL	DX, DX			// __init_array_start
	XORL	CX, CX			// __init_array_end
	XORL	R8, R8			// __fini_array_start
	XORL	R9, R9			// __fini_array_end
	LEAQ	libc_posix_start_dyn(SB), AX
	CALL	AX
hang:
	JMP	hang
