# meshview: a viewer for MD2, OBJ and FBX models on LeptOS, drawn with
# OpenGL 1.1 in an MGF window. A C program (the loaders, GL, MGF and its
# GL view) running a Lua script (the viewer's interface).
#
#   make           build meshview (a LeptOS program: it runs on LeptOS, not here)
#   make lapp      the app pack meshview.lapp, for pkg install on LeptOS
#   make samples   make samples/ again (python3)
#   make clean
#
# On Windows without WSL, LLVM can build it (README.md):
#   make CC_WRAP="tools/clang-cc.sh" LD_WRAP="tools/lld.sh"
DEVKIT ?= ../..
CC     := $(DEVKIT)/bin/leptos-cc
MKPACK := $(DEVKIT)/bin/mkpack
STRIP  ?= strip
CFLAGS ?= -O2 -g -Wall -Wextra
LIBS   := -lmgf -lgfx -lGL -lGLU -limage -llua -lz

# The pack is signed with this key if it exists (devkit docs/pack_keys.md).
PACK_KEY ?= $(HOME)/.config/leptos/pack.key
KEY := $(wildcard $(PACK_KEY))

SRCS    := main.c lmgf.c glview.c lgl.c lmesh.c mesh.c fbx.c
SAMPLES := knot.obj knot.mtl checker.png flag.md2 flag.pcx house.fbx

ifdef CC_WRAP
CCENV := CC="$(abspath $(CC_WRAP))" LD="$(abspath $(LD_WRAP))"
endif

meshview: $(SRCS) $(wildcard *.h)
	$(CCENV) $(CC) $(CFLAGS) -o $@ $(SRCS) $(LIBS)

lapp: meshview.lapp
meshview.lapp: meshview manifest.json main.lua $(addprefix samples/,$(SAMPLES))
	$(STRIP) -o meshview.stripped meshview
	PACK_KEY=$(KEY) $(MKPACK) $@ manifest.json bin/meshview=meshview.stripped \
	    share/meshview/main.lua=main.lua \
	    $(foreach s,$(SAMPLES),share/meshview/samples/$(s)=samples/$(s))
	rm -f meshview.stripped
	@$(if $(KEY),echo "meshview.lapp: signed with $(KEY)",echo "meshview.lapp: NOT signed (no $(PACK_KEY))")

samples:
	python3 tools/make_samples.py samples

clean:
	rm -rf meshview meshview.lapp meshview.stripped

.PHONY: lapp samples clean
