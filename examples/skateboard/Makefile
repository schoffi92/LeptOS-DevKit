# skateboard: a one-level skateboard game for LeptOS in Lua, with achievements
# (require "game": devkit docs/porting-games.md). It runs on LeptOS's
# /bin/lua: nothing to compile, only to pack.
#
#   make lapp   the app pack skateboard.lapp, for pkg install on LeptOS
#   make run    the pack in the LeptOS simulator, on this PC: a LeptOS
#               screen in a window (docs/simulator.md); SIM_FLAGS for its
#               options, e.g. make run SIM_FLAGS="--lang hu"
#   make pot    locale/skateboard.pot from the marked strings, and every
#               locale/<lang>.po brought up to date with it (GNU gettext)
#   make clean
#
# Translations (devkit lua/lua-apps.md): start one with
#   msginit -l de -i locale/skateboard.pot -o locale/de.po
# and fill it in. Every locale/<lang>.po is compiled (msgfmt) into the pack.
#
# Every .lua file here goes into the pack as share/skateboard/<file>; list each
# in manifest.json's "files" too. Other files (pictures, fonts) go in
# DATA, and in "files".
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
SIM_FLAGS ?=
DATA   := achievements.json

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

FILES := $(wildcard *.lua) $(DATA)
PO    := $(wildcard locale/*.po)
MO    := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/skateboard.mo)

all: lapp
lapp: skateboard.lapp
skateboard.lapp: manifest.json $(FILES) $(MO)
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json $(foreach f,$(FILES),share/skateboard/$(f)=$(f)) \
	    $(foreach m,$(MO),$(patsubst locale/build/%,locale/%,$(m))=$(m))
	@$(if $(KEY),echo "skateboard.lapp: signed with $(KEY)",echo "skateboard.lapp: NOT signed (no $(PACK_KEY))")

locale/build/%/LC_MESSAGES/skateboard.mo: locale/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

pot:
	@mkdir -p locale
	xgettext --language=Lua --keyword=_ --keyword=ngettext:1,2 --from-code=UTF-8 \
	    --add-comments=TRANSLATORS: --package-name=skateboard -o locale/skateboard.pot $(wildcard *.lua)
	@for po in $(PO); do msgmerge -q -U --backup=none $$po locale/skateboard.pot; done

run: skateboard.lapp
	$(DEVKIT)/bin/leptos-sim $(SIM_FLAGS) skateboard.lapp

clean:
	rm -rf skateboard.lapp locale/build

.PHONY: all lapp run pot clean
