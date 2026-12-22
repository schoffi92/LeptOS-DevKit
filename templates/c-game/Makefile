# myapp: a LeptOS game in C, with SDL 2 and libgame (achievements, stats,
# saves: devkit docs/porting-games.md).
#
#   make        build myapp (a LeptOS program: it runs on LeptOS, not here)
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS
#   make pot    locale/myapp.pot from the marked strings, and every
#               locale/<lang>.po brought up to date with it (GNU gettext)
#   make clean
#
# Translations (devkit docs/c-apps.md): start one with
#   msginit -l de -i locale/myapp.pot -o locale/de.po
# and fill it in. Every locale/<lang>.po is compiled (msgfmt) into the pack.
#
# Every .c file here is part of the program. Add libraries to LIBS only for
# your own; LeptOS's (SDL2, game, GL, gfx, z, ...) are always available.
# The achievements are declared in achievements.json, which goes into the
# pack as share/myapp/achievements.json (the manifest names it).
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
PO   := $(wildcard locale/*.po)
MO   := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/myapp.mo)

myapp: $(SRCS) $(wildcard *.h)
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LIBS)

lapp: myapp.lapp
myapp.lapp: myapp manifest.json achievements.json $(MO)
	strip -o myapp.stripped myapp
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/myapp=myapp.stripped \
	    share/myapp/achievements.json=achievements.json \
	    $(foreach m,$(MO),$(patsubst locale/build/%,locale/%,$(m))=$(m))
	rm -f myapp.stripped
	@$(if $(KEY),echo "myapp.lapp: signed with $(KEY)",echo "myapp.lapp: NOT signed (no $(PACK_KEY))")

locale/build/%/LC_MESSAGES/myapp.mo: locale/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

pot:
	@mkdir -p locale
	xgettext --keyword=_ --keyword=N_ --from-code=UTF-8 --add-comments=TRANSLATORS: \
	    --package-name=myapp -o locale/myapp.pot $(SRCS)
	@for po in $(PO); do msgmerge -q -U --backup=none $$po locale/myapp.pot; done

clean:
	rm -rf myapp myapp.lapp myapp.stripped locale/build

.PHONY: lapp pot clean
