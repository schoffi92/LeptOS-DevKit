# software: the LeptOS Software Center and its command, scpt.
# On LeptOS itself: make DEVKIT= lapp
#
#   make            build the programs (for LeptOS)
#   make lapp       the app pack software.lapp
#   make host       mkrepo for this machine (needs cJSON and zlib), to publish
#                   a source from Linux
#   make test       build for this machine with -DSW_TEST and run test/*.sh
#   make clean
DEVKIT  ?= ../..
CC      := $(DEVKIT)/bin/leptos-cc
CFLAGS  ?= -O2 -g -Wall -Wextra
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
MKPACK  := $(DEVKIT)/bin/mkpack
HOSTCC  ?= cc
CJSON   ?= -lcjson
CURL    ?= -lcurl

PROGS := scpt software software-root software-check mkrepo
HDRS  := common.h store.h scpt.h

all: $(PROGS)

scpt: scpt.c gitsrc.c store.c common.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ scpt.c gitsrc.c store.c common.c -lcurl -lcjson -lz
software-root: root.c store.c common.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ root.c store.c common.c -lcjson -lz
mkrepo: mkrepo.c common.c common.h
	$(CC) $(CFLAGS) -o $@ mkrepo.c common.c -lcjson -lz
software: window.c store.c common.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ window.c store.c common.c -lmgf -lintl -lcjson -lz
software-check: check.c
	$(CC) $(CFLAGS) -o $@ check.c

# msgfmt, or on LeptOS, which has none, a small one of our own.
MSGFMT := $(if $(shell command -v msgfmt),sh -c 'msgfmt -c -o "$$2" "$$1"' msgfmt,./mo)
$(if $(filter ./mo,$(MSGFMT)),$(patsubst locale/%.po,locale/build/%/LC_MESSAGES/software.mo,$(wildcard locale/*.po)): mo)
mo: mo.c
	$(CC) $(CFLAGS) -o $@ mo.c

PO := $(wildcard locale/*.po)
MO := $(PO:locale/%.po=locale/build/%/LC_MESSAGES/software.mo)
locale/build/%/LC_MESSAGES/software.mo: locale/%.po
	@mkdir -p $(dir $@)
	$(MSGFMT) $< $@

lapp: software.lapp
software.lapp: $(PROGS) manifest.json $(MO)
	for p in $(PROGS); do strip -o $$p.stripped $$p || exit 1; done
	PACK_KEY=$(wildcard $(PACK_KEY)) $(MKPACK) $@ manifest.json $(foreach p,$(PROGS),bin/$(p)=$(p).stripped) \
	    $(foreach m,$(MO),$(patsubst locale/build/%,locale/%,$(m))=$(m))
	rm -f *.stripped

host: host-mkrepo
host-mkrepo: mkrepo.c common.c common.h
	$(HOSTCC) -O2 -Wall -o $@ mkrepo.c common.c $(CJSON) -lz

test:
	mkdir -p build
	cp -r test build/
	$(HOSTCC) -g -DSW_TEST -o build/scpt scpt.c gitsrc.c store.c common.c $(CURL) $(CJSON) -lz
	$(HOSTCC) -g -DSW_TEST -o build/software-root root.c store.c common.c $(CJSON) -lz
	$(HOSTCC) -g -DSW_TEST -o build/software-check check.c
	$(HOSTCC) -g -DSW_TEST -o build/mkrepo mkrepo.c common.c $(CJSON) -lz
	cd build && sh test/mkrepo.sh $(abspath $(DEVKIT)/bin) && sh test/scpt.sh $(abspath $(DEVKIT)/bin)

clean:
	rm -rf $(PROGS) mo software.lapp host-mkrepo *.stripped build locale/build

pot:
	@mkdir -p locale
	xgettext --keyword=_ --keyword=N_ --from-code=UTF-8 --add-comments=TRANSLATORS: \
	    --package-name=software -o locale/software.pot window.c check.c
	@for po in $(PO); do msgmerge -q -U --backup=none $$po locale/software.pot; done

.PHONY: all lapp host test pot clean
