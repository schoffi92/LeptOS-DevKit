# myapp: a LeptOS app in Lua with a module of its own in C.
#
#   make        lib/lua/fast.so, the C module (csrc/fast.c), built with
#               leptos-cc -shared against LeptOS's Lua (liblua.so)
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS
#   make pot    locale/myapp.pot and the locale/<lang>.po files (gettext)
#   make clean
#
# On LeptOS: pkg install myapp.lapp, then applaunch myapp, and its tests
# with lua --test /apps/myapp. The simulator does not load C modules, so
# this template has no make run or make test.
#
# More C modules: csrc/<name>.c becomes lib/lua/<name>.so, with a function
# luaopen_<name>; add it to CMODS, to manifest.json's "files" and to its
# "lua": { "modules" } (with the _VERSION it sets).
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
CC     := $(DEVKIT)/bin/leptos-cc
CFLAGS ?= -O2 -Wall -Wextra
DATA   :=

PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

CMODS := lib/lua/fast.so
SRC   := main.lua $(wildcard src/*.lua)
TESTS := $(wildcard tests/*.lua)
FILES := $(SRC) $(CMODS) $(TESTS) $(DATA)
PO    := $(wildcard locale/*.po)
MO    := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/myapp.mo)

all: $(CMODS)

lib/lua/%.so: csrc/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -shared -o $@ $<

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

clean:
	rm -rf myapp.lapp lib locale/build

.PHONY: all lapp pot clean
