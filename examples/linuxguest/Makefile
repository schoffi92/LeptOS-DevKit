# linuxguest: Linux in a virtual machine on LeptOS, on the serial console.
# On LeptOS itself: make DEVKIT= lapp
#
#   make           build linuxguest (a LeptOS program: it runs on LeptOS, not here)
#   make lapp      the app pack linuxguest.lapp, for pkg install on LeptOS
#   make initrd    initrd.gz of this machine's static busybox (BUSYBOX=...)
#   make clean
DEVKIT  ?= ../..
CC      := $(DEVKIT)/bin/leptos-cc
CFLAGS  ?= -O2 -g -Wall -Wextra
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
BUSYBOX ?= /usr/bin/busybox
MKPACK  := $(DEVKIT)/bin/mkpack
SRCS    := main.c boot.c devices.c

linuxguest: $(SRCS) guest.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

lapp: linuxguest.lapp
linuxguest.lapp: linuxguest manifest.json README.md
	strip -o linuxguest.stripped linuxguest
	PACK_KEY=$(wildcard $(PACK_KEY)) $(MKPACK) $@ manifest.json bin/linuxguest=linuxguest.stripped \
	    share/doc/linuxguest/README.md=README.md
	rm linuxguest.stripped

initrd: initrd.gz
initrd.gz: mkinitrd.sh
	sh mkinitrd.sh $(BUSYBOX) $@

clean:
	rm -f linuxguest linuxguest.lapp initrd.gz

.PHONY: lapp initrd clean
