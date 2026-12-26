// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build leptos && gc

#include "textflag.h"

// System calls for LeptOS are implemented in Go's runtime/syscall_leptos.go.

TEXT ·sysvicall6(SB),NOSPLIT,$0-88
	JMP	syscall·sysvicall6(SB)
