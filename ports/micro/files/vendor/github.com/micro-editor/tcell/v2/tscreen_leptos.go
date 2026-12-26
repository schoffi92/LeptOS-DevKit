// +build leptos

// Copyright 2026 The TCell Authors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use file except in compliance with the License.
// You may obtain a copy of the license at
//
//    http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

package tcell

// LeptOS (ports/micro): the terminal is /dev/tty where there is one, else
// standard input and output, which a program started from LeptOS's
// Terminal has on its pseudo-terminal. Those are not closed at the end.

import (
	"io"
	"os"
)

func openTty() (io.Reader, io.Writer, error) {
	in, err := os.OpenFile("/dev/tty", os.O_RDONLY, 0)
	if err == nil {
		out, err := os.OpenFile("/dev/tty", os.O_WRONLY, 0)
		if err == nil {
			return in, out, nil
		}
		in.Close()
	}
	return os.Stdin, os.Stdout, nil
}

func closeTty(f interface{}) {
	if f != os.Stdin && f != os.Stdout {
		f.(*os.File).Close()
	}
}

func (t *tScreen) fd() int {
	return int(t.out.(*os.File).Fd())
}
