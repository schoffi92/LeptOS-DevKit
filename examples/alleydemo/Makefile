# alleydemo: four 30-second walks down an alley, drawn with LeptOS's
# OpenGL 1.1 in an SDL 2 window (README.md).
#
#   make        build alleydemo (a LeptOS program: it runs on LeptOS, not here)
#   make lapp   the app pack alleydemo.lapp, for pkg install on LeptOS
#   make host   test/host_alleydemo: the demo drawn by Mesa on Linux or WSL,
#               without a window, into PNGs (test/run_host_tests.sh)
#   make clean
DEVKIT ?= ../..
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
STRIP  ?= strip
CFLAGS ?= -O2 -g -Wall -Wextra
LIBS   := -lSDL2 -lGLU -lGL -lz -lm

# The pack is signed with this key if it exists (devkit docs/pack_keys.md).
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

DEMO := demo.c util.c noir.c retro.c wonder.c lane.c

alleydemo: main.c $(DEMO) demo.h
	$(CC) $(CFLAGS) -o $@ main.c $(DEMO) $(LIBS)

lapp: alleydemo.lapp
alleydemo.lapp: alleydemo manifest.json
	$(STRIP) -o alleydemo.stripped alleydemo
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/alleydemo=alleydemo.stripped
	rm -f alleydemo.stripped
	@$(if $(KEY),echo "alleydemo.lapp: signed with $(KEY)",echo "alleydemo.lapp: NOT signed (no $(PACK_KEY))")

host: test/host_alleydemo
test/host_alleydemo: test/host_main.c $(DEMO) demo.h
	gcc $(CFLAGS) -o $@ test/host_main.c $(DEMO) -lEGL -lGLU -lGL -lz -lm

clean:
	rm -rf alleydemo alleydemo.lapp alleydemo.stripped test/host_alleydemo test/shots

.PHONY: lapp host clean
