// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build !leptoshost

package runtime

const (
	_SS_DISABLE = 4  // sigaltstack's "disabled": LeptOS has no alternate stack
	_NSIG       = 32 // number of signals in sigtable array
)
