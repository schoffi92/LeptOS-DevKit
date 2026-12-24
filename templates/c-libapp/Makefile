# myapp: a LeptOS app in C with a shared library of its own.
#
#   make        build libmyapp.so (libsrc/*.c) and myapp, which needs it
#   make lapp   the app pack myapp.lapp: bin/myapp and lib/libmyapp.so
#   make clean
#
# The library goes in the pack's lib/ folder; leptos-cc gives the program
# RUNPATH $ORIGIN/../lib (and the library the name libmyapp.so), and
# LeptOS's ld.so looks there, inside this pack only. More libraries of
# your own: build each the same way, list it in the manifest's files, and
# pass it to the program's link (libraries.md, "A pack's own libraries").
DEVKIT ?= ../..
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
CFLAGS ?= -O2 -g -Wall -Wextra

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

LIB_SRCS := $(wildcard libsrc/*.c)
SRCS     := $(wildcard *.c)

all: myapp

libmyapp.so: $(LIB_SRCS) $(wildcard libsrc/*.h)
	$(CC) $(CFLAGS) -shared -o $@ $(LIB_SRCS)

myapp: $(SRCS) libmyapp.so $(wildcard libsrc/*.h)
	$(CC) $(CFLAGS) -Ilibsrc -o $@ $(SRCS) libmyapp.so

lapp: myapp.lapp
myapp.lapp: myapp libmyapp.so manifest.json
	strip -o myapp.stripped myapp
	strip --strip-unneeded -o libmyapp.stripped libmyapp.so
	PACK_KEY=$(KEY) $(MKPACK) --strict $@ manifest.json bin/myapp=myapp.stripped lib/libmyapp.so=libmyapp.stripped
	rm -f myapp.stripped libmyapp.stripped
	@$(if $(KEY),echo "myapp.lapp: signed with $(KEY)",echo "myapp.lapp: NOT signed (no $(PACK_KEY))")

clean:
	rm -f myapp libmyapp.so myapp.lapp myapp.stripped libmyapp.stripped

.PHONY: all lapp clean
