# myapp: a LeptOS app in Lua, in parts (main.lua, src/, tests/). It runs on
# LeptOS's /bin/lua: nothing to compile, only to pack.
#
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS; every
#               .lua file is compiled on the way (a mistake stops it) and
#               each require is looked for (a warning if not found)
#   make test   tests/*.lua in the LeptOS simulator, on this PC:
#               lua --test, through require "test"
#   make run    the pack in the LeptOS simulator (docs/simulator.md);
#               SIM_FLAGS for its options, e.g. make run SIM_FLAGS="--lang hu"
#   make pot    locale/myapp.pot from the marked strings, and every
#               locale/<lang>.po brought up to date with it (GNU gettext)
#   make clean
#
# Translations (devkit lua/lua-apps.md): start one with
#   msginit -l de -i locale/myapp.pot -o locale/de.po
# and fill it in. Every locale/<lang>.po is compiled (msgfmt) into the pack.
#
# main.lua, src/*.lua and tests/*.lua go into the pack where they are here
# (the pack keeps this folder's layout); list each in manifest.json's
# "files" too. Pictures, sounds and fonts: put them in assets/, name them
# in DATA and "files", and open them with app.asset("assets/...").
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
SIM_FLAGS ?=
DATA   :=

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

SRC   := main.lua $(wildcard src/*.lua)
TESTS := $(wildcard tests/*.lua)
FILES := $(SRC) $(TESTS) $(DATA)
PO    := $(wildcard locale/*.po)
MO    := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/myapp.mo)

all: lapp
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

test: myapp.lapp
	$(DEVKIT)/bin/leptos-sim --as 1000 --mount myapp.lapp -- lua --test /apps/myapp

run: myapp.lapp
	$(DEVKIT)/bin/leptos-sim $(SIM_FLAGS) myapp.lapp

clean:
	rm -rf myapp.lapp locale/build

.PHONY: all lapp test run pot clean
