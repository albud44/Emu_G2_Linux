# prime-arm-front, the skin window of Emu_G2_Linux (on the host).
OUT = ../prive/build
CFLAGS += -O2 -g -std=gnu11 -D_GNU_SOURCE -Wall -Wextra \
	$(shell pkg-config --cflags sdl2 SDL2_image SDL2_ttf)
LDLIBS += $(shell pkg-config --libs sdl2 SDL2_image SDL2_ttf)
# the version: ../VERSION, the only place that has it
EMU_VERSION := $(shell cat ../VERSION)
SRC = front.c skin.c conf.c menu.c capture.c desktop.c
# prime-arm-envoi, prime-arm-recoit: ck-linux's link, built from its sources
# (not copied)
CK = ../ck-linux/CK_Linux/src
CK_SRC = $(addprefix $(CK)/,usbprot.c msg.c hid.c store.c prog.c util.c labels.c log.c)

all: $(OUT)/prime-arm-front $(OUT)/prime-arm-envoi $(OUT)/prime-arm-recoit

$(OUT)/prime-arm-front: $(SRC) $(wildcard *.h) ../VERSION
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DEMU_VERSION='"$(EMU_VERSION)"' -o $@ $(SRC) $(LDLIBS)

$(OUT)/prime-arm-envoi: envoi.c depli.c noeud.c objet.c depli.h noeud.h objet.h $(CK_SRC) $(CK)/zip.c $(wildcard $(CK)/*.h)
	mkdir -p $(OUT)
	$(CC) -O2 -g -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -I$(CK) $(LDFLAGS) -o $@ envoi.c depli.c noeud.c objet.c $(CK_SRC) $(CK)/zip.c -lz

$(OUT)/prime-arm-recoit: recoit.c noeud.c objet.c noeud.h objet.h $(CK_SRC) $(wildcard $(CK)/*.h)
	mkdir -p $(OUT)
	$(CC) -O2 -g -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -I$(CK) $(LDFLAGS) -o $@ recoit.c noeud.c objet.c $(CK_SRC) -lz

clean:
	rm -f $(OUT)/prime-arm-front $(OUT)/prime-arm-envoi $(OUT)/prime-arm-recoit
