// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build leptos && leptoshost

package unix

const utimeOmit = 0x3ffffffe // glibc's, for the host test build
