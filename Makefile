TITLE      := PS4 BRIDGE
VERSION    := 0.50
TITLE_ID   := PSBR00001
CONTENT_ID := IV0000-PSBR00001_00-PS4BRIDGE0000000

TOOLCHAIN  := $(OO_PS4_TOOLCHAIN)
BIN        := $(TOOLCHAIN)/bin/linux
LIBS       := -lc -lkernel -lc++ -lSceVideoOut -lScePad -lSceUserService -lSceSystemService -lSceNetCtl
CXXFLAGS   := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include -isystem $(TOOLCHAIN)/include/c++/v1
LDFLAGS    := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o
# Modulos de sistema que vienen con el kit; se copian al compilar
MODULES    := sce_module/libc.prx sce_module/libSceFios2.prx sce_sys/about/right.sprx
# create-gp4 solo admite carpetas fijas: el panel viaja en assets/misc
WEB        := assets/misc/index.html assets/misc/style.css assets/misc/app.js
FILES      := eboot.bin sce_sys/param.sfo sce_sys/icon0.png $(MODULES) $(WEB)
SFO        := $(BIN)/PkgTool.Core sfo_setentry sce_sys/param.sfo

all: $(CONTENT_ID).pkg

SOURCES := src/main.cpp src/core/log.cpp src/security/auth.cpp src/network/http.cpp \
           src/network/server.cpp src/system/platform_ps4.cpp src/ui/screen.cpp \
           src/filesystem/files.cpp src/pkg/pkg.cpp
OBJECTS := $(SOURCES:src/%.cpp=build/%.o)
HEADERS := $(wildcard src/*/*.h)

build/%.o: src/%.cpp $(HEADERS)
	mkdir -p $(dir $@)
	clang++ $(CXXFLAGS) -c -o $@ $<

eboot.bin: $(OBJECTS)
	ld.lld $^ -o build/app.elf $(LDFLAGS)
	$(BIN)/create-fself -in=build/app.elf -out=build/app.oelf --eboot eboot.bin --paid 0x3800000000000011

$(MODULES):
	mkdir -p $(dir $@)
	cp $(TOOLCHAIN)/samples/hello_world/$@ $@

$(WEB): assets/misc/%: web/%
	mkdir -p $(dir $@)
	cp $< $@

sce_sys/param.sfo: Makefile
	$(BIN)/PkgTool.Core sfo_new $@
	$(SFO) APP_TYPE --type Integer --maxsize 4 --value 1
	$(SFO) APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(SFO) ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(SFO) CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(SFO) CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(SFO) DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(SFO) SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(SFO) TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(SFO) TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(SFO) VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

pkg.gp4: $(FILES)
	$(BIN)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$(FILES)"

$(CONTENT_ID).pkg: pkg.gp4
	$(BIN)/PkgTool.Core pkg_build $< .

# Pruebas en PC (no necesitan el kit de PS4)
HOST_SRC := tests/host_server.cpp tests/platform_host.cpp src/core/log.cpp src/security/auth.cpp \
            src/network/http.cpp src/network/server.cpp src/filesystem/files.cpp src/pkg/pkg.cpp
test:
	mkdir -p build
	g++ -std=c++17 -Wall -Wextra -pthread -o build/host_server $(HOST_SRC)
	python3 tests/test_api.py build/host_server

.PHONY: all test clean

clean:
	rm -rf build assets sce_module sce_sys/about sce_sys/param.sfo eboot.bin pkg.gp4 *.pkg
