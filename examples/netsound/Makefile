# netsound: sound over the network, for LeptOS, on libsound (devkit docs/sound.md).
#
#   make        build netsound (a LeptOS program: it runs on LeptOS, not here)
#   make lapp   the app pack netsound.lapp, for pkg install on LeptOS
#   make check  test its parts here, with this machine's compiler
#   make clean
#
# On LeptOS: make DEVKIT= lapp
DEVKIT ?= ../..
ifeq ($(DEVKIT),)
CC     := leptos-cc
MKPACK := mkpack
else
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
endif
CFLAGS ?= -O2 -g -Wall -Wextra
HOSTCC ?= gcc

# The pack is signed with this key if it exists (devkit docs/pack_keys.md).
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

PARTS := clock.c filter.c rtp.c stream.c
SRCS  := netsound.c $(PARTS)

netsound: $(SRCS) $(wildcard *.h)
	$(CC) $(CFLAGS) -o $@ $(SRCS)

lapp: netsound.lapp
netsound.lapp: netsound manifest.json
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/netsound=netsound
	@$(if $(KEY),echo "$@: signed with $(KEY)",echo "$@: NOT signed (no $(PACK_KEY))")

check: test/check
	./test/check
test/check: test/check.c $(PARTS) $(wildcard *.h)
	$(HOSTCC) $(CFLAGS) -o $@ test/check.c $(PARTS) -lm

clean:
	rm -f netsound netsound.lapp test/check

.PHONY: lapp check clean
