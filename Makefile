SHELL = cmd.exe
.DEFAULT_GOAL := run

CC = gcc
PYTHON ?= python
PYTHON_MSI ?= py -3.12
WEBVIEW2_SDK ?= archive/build-local/native-webview2/sdk/build/native
GREENC_ROOT ?= ../..
LIB = $(GREENC_ROOT)/compiler/libs
GREENC ?= build/greenc.exe
CPPFLAGS += -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DOCC_WITH_BROWSER -DOCC_WITH_DATA \
            -Isrc/app -Isrc/platform -Isrc/data -Isrc/browser -I$(LIB) -isystem "$(WEBVIEW2_SDK)/include"
CFLAGS = -Os -std=c17 -Wall -Wextra -Werror -fmax-errors=3 -ffunction-sections -fdata-sections
LDLIBS = -static -static-libgcc -s -Wl,--gc-sections "$(WEBVIEW2_SDK)/x64/WebView2Loader.dll.lib" \
         -lgdi32 -luser32 -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -lwinhttp \
         -lcrypt32 -lbcrypt -liphlpapi -ladvapi32

MODULES = src/app/core/board_layout.c $(wildcard src/platform/*.c src/data/data_*.c src/browser/browser_*.c)
GENERATED = $(addprefix build/,$(notdir src/main.c $(MODULES)))
HEADERS = $(wildcard src/app/*.h src/platform/*.h src/data/*.h src/browser/*.h)
OBJECTS = $(GENERATED:.c=.o) build/workspace.rc.o
CALLS = $(addprefix bin/calls/,index.html calls.css calls.js directory.js)
EDITOR_FILES = $(wildcard ../editor/bin/editor.exe ../editor/bin/editor-visualize.dll ../editor/bin/assets.zip)
EDITOR = $(if $(filter 3,$(words $(EDITOR_FILES))),$(patsubst ../editor/bin/%,bin/editor/%,$(EDITOR_FILES)))
RUNTIME = bin/occupation.exe bin/WebView2Loader.dll $(CALLS) $(EDITOR)
COPY = $(PYTHON) -c "from pathlib import Path; from shutil import copyfile; p=Path(r'$@'); p.parent.mkdir(parents=True, exist_ok=True); copyfile(r'$<', p)"
PUBLISH = $(PYTHON) -c "from pathlib import Path; Path(r'build/$(@F)').replace(r'$@')"

vpath %.c src/app/core src/platform src/data src/browser
.PHONY: run build launch clean installer test signal-test finish smoke
.SECONDARY: $(GENERATED)

run: build
launch: $(if $(wildcard bin/occupation.exe),,build)
run launch:
	@$(PYTHON) -c "from subprocess import Popen, DEVNULL, DETACHED_PROCESS; Popen(['bin/occupation.exe'], stdin=DEVNULL, stdout=DEVNULL, stderr=DEVNULL, creationflags=DETACHED_PROCESS)"

build installer test: finish

# Finish only after every requested build, package, and test has used the intermediates.
finish: $(RUNTIME) $(if $(filter installer,$(MAKECMDGOALS)),bin/occupation-installer.msi) $(if $(filter test,$(MAKECMDGOALS)),smoke)
	@$(MAKE) --no-print-directory clean

clean:
	@$(PYTHON) -c "from pathlib import Path; from shutil import rmtree; p=Path.cwd()/'build'; p.resolve() == p and not p.is_symlink() or exit('Unsafe build directory'); p.exists() and rmtree(p)"

smoke: $(RUNTIME) | build/.ready
	$(PYTHON) -B test/native_desktop_smoke.py

signal-test:
	cd server && go test ./...

build/.ready:
	$(PYTHON) -c "from pathlib import Path; Path('build').mkdir(exist_ok=True); Path('bin').mkdir(exist_ok=True); Path(r'$@').touch()"

ifeq ($(GREENC),build/greenc.exe)
$(GREENC): $(GREENC_ROOT)/compiler/main.c Makefile | build/.ready
	$(CC) -Os -std=c17 -DGREENC_MAIN -static-libgcc -ffreestanding -fno-builtin -nostdlib -I$(LIB) $< -o $@ -lshell32 -lkernel32 -luser32 -Wl,-egreenc_start
endif

build/main.c: src/main.c $(GREENC) | build/.ready
	$(GREENC) $< -libc --emit-c -o $@

build/%.c: %.c $(GREENC) | build/.ready
	$(GREENC) $< --hosted-module -o $@

build/%.o: build/%.c $(HEADERS) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/workspace.rc.o: src/workspace.rc src/app/workspace_resources.h | build/.ready
	windres -Isrc/app $< -o $@

bin/occupation.exe: $(OBJECTS)
	$(CC) $(OBJECTS) -o build/$(@F) -mwindows $(LDLIBS)
	$(PUBLISH)

bin/WebView2Loader.dll: build/.ready
	$(PYTHON) -c "from pathlib import Path; from shutil import copyfile; p=Path(r'$@'); s=Path(r'$(WEBVIEW2_SDK)/x64/$(@F)'); (not p.exists() or p.read_bytes() != s.read_bytes()) and copyfile(s, p)"

bin/calls/%: assets/calls/%
	$(COPY)

bin/editor/%: ../editor/bin/%
	$(COPY)

bin/occupation-installer.msi: installer/package.py $(RUNTIME) | build/.ready
	$(PYTHON_MSI) -W ignore::DeprecationWarning -B $< bin build/$(@F)
	$(PUBLISH)
