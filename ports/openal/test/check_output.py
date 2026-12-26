"""check_output.py OUT - what audiod_standin.c took from OpenAL while altest
played (OUT: 16-bit samples; OUT.info: rate channels frames underruns
name): the stream's format, a 440 Hz tone on the left then 880 Hz on the
right, about two seconds of sound, and no gaps while it played. Prints
PASS or FAIL per check; the exit status is the number of failures."""
import array
import math
import sys

out = sys.argv[1]
rate, channels, frames, underruns, name = open(out + ".info").read().split(None, 4)
rate, channels, frames, underruns, name = int(rate), int(channels), int(frames), int(underruns), name.strip()
data = array.array("h", open(out, "rb").read())
fails = 0


def check(what, ok, detail=""):
    global fails
    print(("PASS " if ok else "FAIL ") + what + ("" if ok else ": " + detail))
    fails += not ok


check("stream format: 44100 Hz stereo", rate == 44100 and channels == 2, "%d Hz, %d ch" % (rate, channels))
check("stream named after the program", name == "altest", repr(name))
left, right = data[0::2], data[1::2]


def rms(xs):
    return math.sqrt(sum(x * x for x in xs) / max(len(xs), 1))


def pitch(xs):
    """Zero crossings per second / 2."""
    n = sum(1 for a, b in zip(xs, xs[1:]) if (a < 0) != (b < 0))
    return n / 2 / (len(xs) / rate)


# The sound: where the samples are loud (10 ms windows).
win = rate // 100
loud = [i for i in range(0, len(left) - win, win)
        if rms(left[i:i + win]) + rms(right[i:i + win]) > 500]
check("about two seconds of sound", loud and 1.8 <= (len(loud) * win) / rate <= 2.3,
      "%.2f s" % ((len(loud) * win) / rate if loud else 0))
if loud:
    start, end = loud[0], loud[-1] + win
    mid = (start + end) // 2
    q = (end - start) // 8
    a = slice(start + q, mid - q)          # the middle of the first tone
    b = slice(mid + q, end - q)            # the middle of the second
    la, ra, lb, rb = rms(left[a]), rms(right[a]), rms(left[b]), rms(right[b])
    check("first tone on the left", la > 2 * ra, "L %.0f R %.0f" % (la, ra))
    check("second tone on the right", rb > 2 * lb, "L %.0f R %.0f" % (lb, rb))
    pa, pb = pitch(left[a]), pitch(right[b])
    check("first tone 440 Hz", abs(pa - 440) < 10, "%.1f Hz" % pa)
    check("second tone 880 Hz", abs(pb - 880) < 15, "%.1f Hz" % pb)
    # Within each one-second tone (between them altest starts the next).
    spans = [range(start + win, start + rate - 2 * win, win), range(end - rate + 2 * win, end - win, win)]
    gaps = [i for sp in spans for i in sp if rms(left[i:i + win]) + rms(right[i:i + win]) < 50]
    check("no silent gaps within the tones", not gaps, "%d gaps of 10 ms" % len(gaps))
check("no underruns (the ring never ran dry while playing)", underruns <= 1, "%d" % underruns)
print("%d failed" % fails)
sys.exit(fails)
