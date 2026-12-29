# myapp: a LeptOS app in Lua with a module of its own in C.
#
#   make        lib/lua/fast.so, the C module (csrc/fast.c), built with
#               leptos-cc -shared against LeptOS's Lua (liblua.so)
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS
#   make test   tests/*.lua in the LeptOS simulator, on this PC
#   make run    the pack in the LeptOS simulator (docs/simulator.md);
#               SIM_FLAGS for its options, e.g. make run SIM_FLAGS="--lang hu"
#   make pot    locale/myapp.pot and the locale/<lang>.po files (gettext)
#   make clean
#
# For the simulator the C modules are compiled a second time, for this PC
# (leptos-cc --sim), into build/sim/. That shows their logic is right, not
# that LeptOS's build of them is: before you publish the app, run its tests
# on LeptOS too (pkg install myapp.lapp, lua --test /apps/myapp).
#
# More C modules: csrc/<name>.c becomes lib/lua/<name>.so, with a function
# luaopen_<name>; add it to CMODS, to manifest.json's "files" and to its
# "lua": { "modules" } (with the _VERSION it sets).
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
CC     := $(DEVKIT)/bin/leptos-cc
CFLAGS ?= -O2 -Wall -Wextra
SIM_FLAGS ?=
DATA   :=

PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

CMODS := lib/lua/fast.so
SIM   := build/sim/$(or $(LEPTOS_SIM_HOST),linux)
SIM_CMODS := $(CMODS:lib/lua/%=$(SIM)/%)
SRC   := main.lua $(wildcard src/*.lua)
TESTS := $(wildcard tests/*.lua)
FILES := $(SRC) $(CMODS) $(TESTS) $(DATA)
PO    := $(wildcard locale/*.po)
MO    := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/myapp.mo)

all: $(CMODS)

lib/lua/%.so: csrc/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -shared -o $@ $<

$(SIM)/%.so: csrc/%.c
	@mkdir -p $(dir $@)
	$(CC) --sim $(CFLAGS) -shared -o $@ $<

lapp: myapp.lapp
myapp.lapp: manifest.json $(FILES) $(MO)
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json $(foreach f,$(FILES),$(f)=$(f)) \
	    $(foreach m,$(MO),$(patsubst locale/build/%,locale/%,$(m))=$(m))
	@$(if $(KEY),echo "myapp.lapp: signed with $(KEY)",echo "myapp.lapp: NOT signed (no $(PACK_KEY))")

locale/build/%/LC_MESSAGES/myapp.mo: locale/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

pot:
	@mkdir -p locale
	xgettext --language=Lua --keyword=_ --keyword=ngettext:1,2 --from-code=UTF-8 \
	    --add-comments=TRANSLATORS: --package-name=myapp -o locale/myapp.pot $(SRC)
	@for po in $(PO); do msgmerge -q -U --backup=none $$po locale/myapp.pot; done

test: myapp.lapp $(SIM_CMODS)
	$(DEVKIT)/bin/leptos-sim --cmodules $(SIM) --as 1000 --mount myapp.lapp -- lua --test /apps/myapp

run: myapp.lapp $(SIM_CMODS)
	$(DEVKIT)/bin/leptos-sim --cmodules $(SIM) $(SIM_FLAGS) myapp.lapp

clean:
	rm -rf myapp.lapp lib build locale/build

.PHONY: all lapp test run pot clean
