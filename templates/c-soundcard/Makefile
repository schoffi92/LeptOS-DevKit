# myapp: a sound card in software for LeptOS, on libsound (devkit docs/sound.md).
#
#   make        build myapp (a LeptOS program: it runs on LeptOS, not here)
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS
#   make clean
#
# Every .c file here is part of the program. Add libraries to LIBS only for
# your own; LeptOS's (sound, gfx, z, ...) are always available.
DEVKIT ?= ../..
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
CFLAGS ?= -O2 -g -Wall -Wextra
LIBS   :=

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

SRCS := $(wildcard *.c)

myapp: $(SRCS) $(wildcard *.h)
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LIBS)

lapp: myapp.lapp
myapp.lapp: myapp manifest.json
	strip -o myapp.stripped myapp
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/myapp=myapp.stripped
	rm -f myapp.stripped
	@$(if $(KEY),echo "myapp.lapp: signed with $(KEY)",echo "myapp.lapp: NOT signed (no $(PACK_KEY))")

clean:
	rm -f myapp myapp.lapp myapp.stripped

.PHONY: lapp clean
