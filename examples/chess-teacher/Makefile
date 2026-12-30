# chess-teacher: a LeptOS app in Lua that teaches chess, with an optional
# module in C and SQLite if it is installed (README.md).
#
#   make lapp   the app pack chess.lapp, for pkg install on LeptOS
#   make run    the pack in the LeptOS simulator (docs/simulator.md), where
#               the opponent is the slower one in Lua; SIM_FLAGS for options
#   make test   the tests: in the simulator (tests/*_test.lua, and the app
#               used with mouse and keys, tests/ui/), and on this machine
#               with the C modules (tests/run_host_tests.sh)
#   make pot    locale/chess.pot from the marked strings, and every
#               locale/<lang>.po brought up to date with it (GNU gettext)
#   make clean
#
# Needs gcc and binutils, on Linux or in WSL. On LeptOS, with the make pack:
#   make DEVKIT= HOSTCC=cc lapp
#
# Translations (devkit lua/lua-apps.md): start one with
#   msginit -l hu -i locale/chess.pot -o locale/hu.po
# and list locale/hu/LC_MESSAGES/chess.mo in manifest.json's "files".
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
CC     := $(DEVKIT)/bin/leptos-cc
HOSTCC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
SIM_FLAGS ?=
NAME   := chess

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

SRC   := main.lua $(wildcard src/*.lua) $(wildcard src/lessons/*.lua)
TESTS := $(wildcard tests/*.lua)
FILES := $(SRC) $(TESTS) lib/lua/chesscore.so assets/endings.bin $(wildcard assets/pieces/*.png)
PO    := $(wildcard locale/*.po)
MO    := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/$(NAME).mo)

all: lapp

lib/lua/%.so: csrc/%.c csrc/rules.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -shared -o $@ $<

# Every position of three small endings, solved (about 10 seconds, once)
assets/endings.bin: tools/mktables.c csrc/rules.h
	@mkdir -p build
	$(HOSTCC) $(CFLAGS) -fopenmp -o build/mktables tools/mktables.c
	build/mktables $@

lapp: $(NAME).lapp
$(NAME).lapp: manifest.json $(FILES) $(MO)
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json $(foreach f,$(FILES),$(f)=$(f)) \
	    $(foreach m,$(MO),$(patsubst locale/build/%,locale/%,$(m))=$(m))
	@$(if $(KEY),echo "$@: signed with $(KEY)",echo "$@: NOT signed (no $(PACK_KEY))")

locale/build/%/LC_MESSAGES/$(NAME).mo: locale/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

pot:
	@mkdir -p locale
	xgettext --language=Lua --keyword=_ --keyword=ngettext:1,2 --keyword=tr --from-code=UTF-8 \
	    --add-comments=TRANSLATORS: --package-name=$(NAME) -o locale/$(NAME).pot $(SRC)
	@for po in $(PO); do msgmerge -q -U --backup=none $$po locale/$(NAME).pot; done

test: sim-test ui-test host-test
sim-test: $(NAME).lapp
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
	$(DEVKIT)/bin/leptos-sim --as 1000 --mount $(NAME).lapp -- lua --test /apps/$(NAME)
ui-test: $(NAME).lapp
	sh tests/ui/run.sh
host-test: assets/endings.bin
	sh tests/run_host_tests.sh

run: $(NAME).lapp
	$(DEVKIT)/bin/leptos-sim $(SIM_FLAGS) $(NAME).lapp

clean:
	rm -rf $(NAME).lapp lib build locale/build assets/endings.bin

.PHONY: all lapp pot test sim-test ui-test host-test run clean
