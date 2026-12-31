# testd: the test service, for LeptOS in a virtual machine (docs/testing.md).
#
#   make        build testd (a LeptOS program: it runs on LeptOS, not here)
#   make lapp   the pack testd.lapp; on LeptOS, as root:
#                 pkg install testd.lapp     its daemon file, and it starts
#                 daemon log testd          what it wrote
#                 daemon pause|resume|stop|start testd
#   make clean
#
# Every .c file here is part of the program. Add libraries to LIBS only for
# your own; LeptOS's (daemon, curl, z, ...) are always available.
DEVKIT ?= ../..
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
CFLAGS ?= -O2 -g -Wall -Wextra
LIBS   := -lz

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

SRCS := $(wildcard *.c)

testd: $(SRCS) $(wildcard *.h)
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LIBS)

lapp: testd.lapp
testd.lapp: testd manifest.json
	strip -o testd.stripped testd
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/testd=testd.stripped
	rm -f testd.stripped
	@$(if $(KEY),echo "testd.lapp: signed with $(KEY)",echo "testd.lapp: NOT signed (no $(PACK_KEY))")

clean:
	rm -f testd testd.lapp testd.stripped

.PHONY: lapp clean
