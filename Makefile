PS5_PAYLOAD_SDK ?= /Users/elmineiro/.gemini/antigravity/scratch/ps5-payload-sdk
LLVM_CONFIG ?= /opt/homebrew/opt/llvm@18/bin/llvm-config
export PS5_PAYLOAD_SDK
export LLVM_CONFIG

include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

VERSION := 1.0.12
ELF := Oficina_v$(VERSION).elf
SHA := $(ELF).sha256

SRCS := src/main.c src/util.c src/disks.c src/dl_engine.c src/catch.c src/debrid.c src/pkg_install.c src/saves_engine.c src/launcher.c src/server.c
CFLAGS := -O2 -Wall -Wextra -Isrc -D_GNU_SOURCE
LDFLAGS := -lSceFsInternalForVsh -lSceNotification -lSceIpmi -lSceAppInstUtil -lSceSystemService -lSceUserService -lSceNet -lSceSsl -lSceHttp -lpthread

.PHONY: all clean ui icon certs

all: ui icon certs $(ELF) $(SHA)

ui: src/web_ui.h
icon: src/icon_png.h
certs: src/certs_pem.h

src/web_ui.h: web/index.html tools_gen_ui.py
	python3 tools_gen_ui.py

src/icon_png.h: tools_gen_icon.py
	python3 tools_gen_icon.py

src/certs_pem.h: certs/mozilla-roots.pem tools_gen_certs.py
	python3 tools_gen_certs.py

$(ELF): $(SRCS) src/common.h src/web_ui.h src/icon_png.h src/certs_pem.h
	$(CC) $(CFLAGS) -o $(ELF) $(SRCS) $(LDFLAGS)

$(SHA): $(ELF)
	shasum -a 256 $(ELF) > $(SHA)

clean:
	rm -f $(ELF) $(SHA) src/web_ui.h src/icon_png.h src/certs_pem.h web/icon0.png
