#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# system.sh - the name of the system it runs on, as src/system.h has it.
case $(uname -s) in
Linux) OS=linux;;
FreeBSD) OS=freebsd;;
*) echo "system.sh: SACL does not know $(uname -s) yet" >&2; exit 1;;
esac
case $(uname -m) in
x86_64 | amd64) echo "$OS-x86_64";;
aarch64 | arm64) echo "$OS-aarch64";;
*) echo "system.sh: SACL does not know $(uname -m) yet" >&2; exit 1;;
esac
