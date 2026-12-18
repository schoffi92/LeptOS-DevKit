# myapp: a LeptOS app in Lua. It runs on LeptOS's /bin/lua: nothing to
# compile, only to pack.
#
#   make lapp   the app pack myapp.lapp, for pkg install on LeptOS
#   make run    the pack in the LeptOS simulator, on this PC: a LeptOS
#               screen in a window (docs/simulator.md); SIM_FLAGS for its
#               options, e.g. make run SIM_FLAGS="--lang hu"
#   make clean
#
# Every .lua file here goes into the pack as share/myapp/<file>; list each
# in manifest.json's "files" too. Other files (pictures, fonts) go in
# DATA, and in "files".
DEVKIT ?= ../..
MKPACK := $(DEVKIT)/bin/mkpack
SIM_FLAGS ?=
DATA   :=

# The pack is signed with this key if it exists (devkit docs/pack_keys.md):
# a LeptOS built on this machine trusts it. Without one the pack is
# unsigned and installs only with pkg install --allow-untrusted.
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

FILES := $(wildcard *.lua) $(DATA)

all: lapp
lapp: myapp.lapp
myapp.lapp: manifest.json $(FILES)
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json $(foreach f,$(FILES),share/myapp/$(f)=$(f))
	@$(if $(KEY),echo "myapp.lapp: signed with $(KEY)",echo "myapp.lapp: NOT signed (no $(PACK_KEY))")

run: myapp.lapp
	$(DEVKIT)/bin/leptos-sim $(SIM_FLAGS) myapp.lapp

clean:
	rm -f myapp.lapp

.PHONY: all lapp run clean
