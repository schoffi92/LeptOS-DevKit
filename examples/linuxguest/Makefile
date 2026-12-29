# linuxguest: Linux in a virtual machine on LeptOS, on the serial console.
#
#   make           build linuxguest (a LeptOS program: it runs on LeptOS, not here)
#   make initrd    initrd.gz of this machine's static busybox (BUSYBOX=...)
#   make clean
DEVKIT  ?= ../..
CC      := $(DEVKIT)/bin/leptos-cc
CFLAGS  ?= -O2 -g -Wall -Wextra
BUSYBOX ?= /usr/bin/busybox
SRCS    := main.c boot.c devices.c

linuxguest: $(SRCS) guest.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

initrd: initrd.gz
initrd.gz: mkinitrd.sh
	sh mkinitrd.sh $(BUSYBOX) $@

clean:
	rm -f linuxguest initrd.gz

.PHONY: initrd clean
