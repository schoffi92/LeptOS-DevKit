// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build ignore

/*
Input to cgo -godefs (ports/micro/mkdefs.sh): against LeptOS's headers it
gives zerrors_leptos_amd64.go; against glibc's, for the host test build,
zerrors_leptoshost_amd64.go.
*/

package unix

/*
#include <termios.h>
#include <sys/ioctl.h>
*/
import "C"

type Termios C.struct_termios

type Winsize C.struct_winsize

const (
	TIOCGWINSZ = C.TIOCGWINSZ
	TIOCSWINSZ = C.TIOCSWINSZ
	TIOCSCTTY  = C.TIOCSCTTY
	TIOCNOTTY  = C.TIOCNOTTY
	TIOCGPGRP  = C.TIOCGPGRP
	TIOCSPGRP  = C.TIOCSPGRP
	FIONREAD   = C.FIONREAD

	TCSANOW   = C.TCSANOW
	TCSADRAIN = C.TCSADRAIN
	TCSAFLUSH = C.TCSAFLUSH

	IGNBRK  = C.IGNBRK
	BRKINT  = C.BRKINT
	IGNPAR  = C.IGNPAR
	PARMRK  = C.PARMRK
	INPCK   = C.INPCK
	ISTRIP  = C.ISTRIP
	INLCR   = C.INLCR
	IGNCR   = C.IGNCR
	ICRNL   = C.ICRNL
	IXON    = C.IXON
	IXANY   = C.IXANY
	IXOFF   = C.IXOFF
	OPOST   = C.OPOST
	ONLCR   = C.ONLCR
	CSIZE   = C.CSIZE
	CS5     = C.CS5
	CS6     = C.CS6
	CS7     = C.CS7
	CS8     = C.CS8
	CSTOPB  = C.CSTOPB
	CREAD   = C.CREAD
	PARENB  = C.PARENB
	PARODD  = C.PARODD
	HUPCL   = C.HUPCL
	CLOCAL  = C.CLOCAL
	ISIG    = C.ISIG
	ICANON  = C.ICANON
	ECHO    = C.ECHO
	ECHOE   = C.ECHOE
	ECHOK   = C.ECHOK
	ECHONL  = C.ECHONL
	NOFLSH  = C.NOFLSH
	TOSTOP  = C.TOSTOP
	IEXTEN  = C.IEXTEN
	VEOF    = C.VEOF
	VEOL    = C.VEOL
	VERASE  = C.VERASE
	VINTR   = C.VINTR
	VKILL   = C.VKILL
	VMIN    = C.VMIN
	VQUIT   = C.VQUIT
	VSTART  = C.VSTART
	VSTOP   = C.VSTOP
	VSUSP   = C.VSUSP
	VTIME   = C.VTIME
)
