# Testing in a virtual machine

`bin/leptos-test` drives a LeptOS in a VirtualBox machine from the PC: it
runs commands there as any user, copies files in and out, installs packs,
waits for windows, clicks, types and takes pictures. Every command ends with
a status a script can use. It needs Python 3.8 or newer and VirtualBox, on
Windows (`leptos-test.cmd`) or Linux.

In the machine, `testd` (`examples/testd`) does the work. The two talk over
the machine's second serial port, so no network, address or password is
needed, and it goes on working when a test takes the network down.

**`testd` gives root to whoever holds that serial port. Install it only in
machines made for tests.** It does not start on a real computer, it is on no
LeptOS disc, and nothing reaches it over the network.

## A machine

```
cd examples/testd && make lapp                  # testd.lapp, once (on Linux or LeptOS)

leptos-test new try leptos.iso                  # a machine that boots this disc
leptos-test start try                           # no window; see it in VirtualBox with "Show"
```

Open a Terminal in it (VirtualBox's "Show"), and leave it in front. Then:

```
leptos-test setup try                           # types the pkg install there, and jack's password
VBoxManage snapshot try take ready --live
```

`setup` is needed once. From then on a clean, running machine takes
seconds:

```
leptos-test stop try
VBoxManage snapshot try restore ready
leptos-test start try
leptos-test -m try wait ready
```

A LeptOS started from its disc keeps nothing when it is switched off, but a
snapshot taken while it runs (`--live`) has its memory too.

A machine you have already: switch it off, `leptos-test attach NAME`, start
it, and install `testd.lapp` there. With LeptOS installed on its disk,
`leptos-test clone FROM NAME` makes a copy to test in (`--snapshot S`: of a
snapshot, sharing its disk). The copy has no port forwardings, which would
clash with the original's.

`leptos-test remove NAME` deletes a machine and its disks, but only one that
`new` or `clone` made.

## A test

```
export LEPTOS_TEST_MACHINE=try                  # or -m try each time

leptos-test install counter.lapp
leptos-test run -u jack 'ls -l ~'
leptos-test run -u jack 'applaunch counter >/dev/null 2>&1 &'
leptos-test wait window Counter -t 10
leptos-test click Counter 40 60                 # from the corner of the window's content
leptos-test type 'hello'
leptos-test key ctrl+s
leptos-test shot after.png
leptos-test get /home/jack/notes.txt
```

`leptos-test --help` lists every command.

| Status | |
|---|---|
| `run`: the command's own | 128 + the signal's number if a signal ended it |
| 124 | out of time (`run -t`, `wait -t`) |
| 125 | leptos-test itself could not do it; it says why |

- `run` with one word gives it to the shell; with several it runs that
  program with exactly those arguments. Its output comes as it is written.
  If leptos-test is stopped, the command in the machine is ended as well.
- `run` has no terminal and no input. What it leaves in the background goes
  on running.
- A window is named by its title, a part of it, or its number in
  `leptos-test windows`. A click is refused if another window is in the way.
- In Git Bash on Windows, put `MSYS_NO_PATHCONV=1` before a command with a
  path on LeptOS, or Git Bash rewrites the path. Files on the PC are then
  written `D:/folder/file`, not `/d/folder/file`.

## The system's own boot tests

A LeptOS disc built with its tests (`TESTS=1`) runs them at the start.
`testd` is not needed for this: the result is read from the kernel's log.

```
leptos-test new boot leptos-tests.iso
leptos-test start boot
leptos-test -m boot wait tests -t 600           # how many passed, and which failed
leptos-test -m boot log > boot.log
leptos-test remove boot
```

## Limits

- The serial port carries about 11 KB a second. Most things are packed on
  the way, but 1 MB that cannot be packed (a `.lapp`, a picture) can take a
  minute and a half to fetch.
- One leptos-test at a time for each machine. Several machines can be driven
  at once.
- `testd` ends `serecho`, a demonstration that LeptOS starts on the same
  port. Without that, half of what is sent would go there.
- `windows`, `wait window` and clicks in a window need `wndls`, which older
  LeptOS versions do not have.
- After installing a newer `testd.lapp`, restart it:
  `leptos-test run '(sleep 1; daemon restart testd) >/dev/null 2>&1 &'`
