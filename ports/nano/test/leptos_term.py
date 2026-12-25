"""leptos_term.py - a screen that does only what LeptOS's Terminal does.

The Terminal (TERM=ansi on LeptOS) was tried escape by escape in the
simulator: it does cursor addressing (CUP, CHA, VPA, CUF, CUB, ESC 7/8),
erasing (ED 0 and 2, EL 0, 1 and 2), SGR (bold, reverse, 16 colours), the
cursor's visibility (?25) and xterm's key mode (?2027); it wraps at the last
column on the next character (as xterm does), and a line feed on the last
row scrolls the whole screen. It ignores everything else: insert and delete
of characters and lines, scrolling regions, index, reverse index, insert
mode, the alternate screen, line drawing characters, 256 colours, dim and
underline.

Screen.feed() plays a program's output, and keeps in .unsupported every
sequence the Terminal would have ignored: a program is drawn right only if
that list stays empty.
"""

import re

SGR_OK = {0, 1, 7, 27, 39, 49} | set(range(30, 38)) | set(range(40, 48)) \
    | set(range(90, 98)) | set(range(100, 108))


class Screen:
    def __init__(self, rows=25, cols=80):
        self.rows, self.cols = rows, cols
        self.grid = [[" "] * cols for _ in range(rows)]
        self.r = self.c = 0
        self.pending = False            # at the last column, wrap on the next char
        self.saved = (0, 0)
        self.unsupported = []
        self.buf = b""

    def text(self, row):
        return "".join(self.grid[row]).rstrip()

    def dump(self):
        return "\n".join("%2d|%s" % (i, self.text(i)) for i in range(self.rows))

    def _lf(self):
        if self.r == self.rows - 1:
            del self.grid[0]
            self.grid.append([" "] * self.cols)
        else:
            self.r += 1

    def _put(self, ch):
        if self.pending:
            self.c = 0
            self._lf()
            self.pending = False
        self.grid[self.r][self.c] = ch
        if self.c == self.cols - 1:
            self.pending = True
        else:
            self.c += 1

    def _goto(self, r, c):
        self.r = max(0, min(self.rows - 1, r))
        self.c = max(0, min(self.cols - 1, c))
        self.pending = False

    def _csi(self, private, params, final):
        seq = "\\E[" + private + ";".join(params) + final
        nums = [int(p) if p else 0 for p in params] or [0]
        if private == "?":
            if final in "hl" and all(n in (25, 2027) for n in nums):
                return
            # Bracketed paste: nano asks for it by itself (not from terminfo).
            # The Terminal passes over private modes it lacks, drawing
            # nothing (seen with ?1049), and a paste comes as typed.
            if final in "hl" and nums == [2004]:
                return
            self.unsupported.append(seq)
            return
        if private:
            self.unsupported.append(seq)
            return
        n = nums[0]
        if final in "Hf":
            r = nums[0] if len(nums) > 0 else 1
            c = nums[1] if len(nums) > 1 else 1
            self._goto(max(r, 1) - 1, max(c, 1) - 1)
        elif final == "G":
            self._goto(self.r, max(n, 1) - 1)
        elif final == "d":
            self._goto(max(n, 1) - 1, self.c)
        elif final == "C":
            self._goto(self.r, self.c + max(n, 1))
        elif final == "D":
            self._goto(self.r, self.c - max(n, 1))
        elif final == "J" and n in (0, 2):
            if n == 0:
                self.grid[self.r][self.c:] = [" "] * (self.cols - self.c)
                for i in range(self.r + 1, self.rows):
                    self.grid[i] = [" "] * self.cols
            else:
                self.grid = [[" "] * self.cols for _ in range(self.rows)]
        elif final == "K" and n in (0, 1, 2):
            if n == 0:
                self.grid[self.r][self.c:] = [" "] * (self.cols - self.c)
            elif n == 1:
                self.grid[self.r][:self.c + 1] = [" "] * (self.c + 1)
            else:
                self.grid[self.r] = [" "] * self.cols
        elif final == "m":
            if not all(x in SGR_OK for x in nums):
                self.unsupported.append(seq)
        else:
            self.unsupported.append(seq)

    def feed(self, data):
        s = (self.buf + data).decode("utf-8", "replace")
        self.buf = b""
        i = 0
        while i < len(s):
            ch = s[i]
            if ch == "\x1b":
                m = re.match(r"\x1b\[([?>=]?)([0-9;]*)([@-~])", s[i:])
                if m:
                    self._csi(m.group(1), m.group(2).split(";") if m.group(2) else [], m.group(3))
                    i += m.end()
                    continue
                if i + 1 >= len(s):
                    self.buf = s[i:].encode()
                    return
                nxt = s[i + 1]
                if nxt == "7":
                    self.saved = (self.r, self.c)
                elif nxt == "8":
                    self._goto(*self.saved)
                elif nxt in "()" and i + 2 < len(s):
                    self.unsupported.append("\\E" + s[i + 1:i + 3])
                    i += 1
                else:
                    self.unsupported.append("\\E" + nxt)
                i += 2
                continue
            if ch == "\r":
                self.c = 0
                self.pending = False
            elif ch == "\n":
                self._lf()
                self.pending = False
            elif ch == "\b":
                self._goto(self.r, self.c - 1)
            elif ch == "\t":
                self._goto(self.r, min(self.cols - 1, (self.c // 8 + 1) * 8))
            elif ch == "\a":
                pass
            elif ord(ch) < 32 or ord(ch) == 127:
                self.unsupported.append("^%c" % (ord(ch) + 64 & 127))
            else:
                self._put(ch)
            i += 1
