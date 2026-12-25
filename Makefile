EXE    ?= ../CORUM3/Corum3.exe
CC      = clang
# COMMON goes to both the Mac and the Windows compiler; CFLAGS is for the Mac only.
COMMON  = -O1 -g1 -fno-strict-aliasing -fwrapv -ffp-contract=off -Iruntime -Igenerated
# macOS 11 or later; SDL2 and a trimmed FFmpeg built for that are in mac/ and go inside the app.
MACMIN  = -mmacosx-version-min=11.0 -arch arm64
CFLAGS  = $(COMMON) $(MACMIN)
SDLC   := -Imac/include/SDL2 -Imac/include -D_THREAD_SAFE
SDLL   := -Lmac/lib -lSDL2-2.0.0 -lavformat.63 -lavcodec.63 -lswscale.10 -lswresample.7 -lavutil.61 -framework Cocoa \
          -Wl,-rpath,@executable_path/../Frameworks -Wl,-rpath,@executable_path/../mac/lib
GENSRC  = $(wildcard generated/*.c)
OBJ     = $(GENSRC:generated/%.c=build/gen_%.o) build/main.o build/win32.o build/ddraw.o build/user.o build/movie.o build/sound.o build/wide.o build/launcher.o
all: build/corum3
translate:
	python3 tools/recomp.py $(EXE) generated --extra extra.txt --patches patches.txt
build/corum3: $(OBJ)
	$(CC) $(MACMIN) -o $@ $^ $(SDLL)
build/gen_%.o: generated/%.c runtime/recomp.h generated/funcs.h | build
	$(CC) $(CFLAGS) -w -c $< -o $@
build/%.o: runtime/%.c runtime/*.h | build
	$(CC) $(CFLAGS) $(SDLC) -Wall -c $< -o $@
build/launcher.o: runtime/launcher.m | build
	$(CC) -O1 $(MACMIN) -fobjc-arc -Wall -c $< -o $@
build/wide.o: generated/funcs.h
build:
	mkdir -p $@
# Finished builds go to RECOMP (Mac), RECOMP_WINDOWS and RECOMP_LINUX inside GAMES; set GAMES in local.mk, which is not in git.
-include local.mk
GAMES  ?= $(CURDIR)/build/out
APP    ?= $(GAMES)/RECOMP/Corum III/Corum III.app
build/icon.icns: assets/icon.png tools/icon.swift | build
	swift tools/icon.swift assets/icon.png build/icon.png
	mkdir -p build/icon.iconset
	for s in 16 32 128 256 512; do sips -z $$s $$s build/icon.png --out build/icon.iconset/icon_$${s}x$$s.png >/dev/null; \
	  sips -z $$((s*2)) $$((s*2)) build/icon.png --out build/icon.iconset/icon_$${s}x$${s}@2x.png >/dev/null; done
	iconutil -c icns build/icon.iconset -o $@
app: build/corum3 build/icon.icns
	mkdir -p "$(APP)/Contents/MacOS" "$(APP)/Contents/Resources"
	cp build/corum3 "$(APP)/Contents/MacOS/corum3"
	cp build/icon.icns "$(APP)/Contents/Resources/icon.icns"
	cp assets/Info.plist "$(APP)/Contents/Info.plist"
	mkdir -p "$(APP)/Contents/Frameworks"
	cp mac/lib/*.dylib "$(APP)/Contents/Frameworks/"
	cp mac/*-LICENSE.txt "$(APP)/Contents/Resources/"
	codesign --force --sign - "$(APP)/Contents/Frameworks/"*.dylib
	codesign --force --sign - "$(APP)"
	touch "$(APP)"
run: build/corum3
	-@./build/corum3 ../CORUM3   # the game always exits with code 1
test:
	python3 tests/difftest.py $(EXE)
clean:
	rm -rf build
.PHONY: all windows translate run app test clean

# Windows version, cross-compiled with Homebrew's mingw-w64; win/sdl2 and win/ffmpeg hold the Windows libraries.
WCC     = x86_64-w64-mingw32-gcc
WDIR    = build/win/Corum III for Windows
WZIP   ?= $(GAMES)/RECOMP_WINDOWS/Corum III for Windows.zip
WOBJ    = $(GENSRC:generated/%.c=build/win/gen_%.o) $(addprefix build/win/,main.o win32.o ddraw.o user.o movie.o sound.o wide.o launcher_win.o app.o)
WFLAGS  = $(COMMON) -std=gnu17 -Iwin/sdl2/include/SDL2 -Iwin/ffmpeg/include -DSDL_MAIN_HANDLED
WLIBS   = -Lwin/sdl2/lib -Lwin/ffmpeg/lib -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lcomctl32 -lgdi32 -lm
WDLL    = win/sdl2/bin/SDL2.dll $(foreach d,avcodec avformat avutil swscale swresample,$(wildcard win/ffmpeg/bin/$(d)-*.dll))
build/win:
	mkdir -p $@
build/win/gen_%.o: generated/%.c runtime/recomp.h generated/funcs.h | build/win
	$(WCC) $(WFLAGS) -g0 -w -c $< -o $@
build/win/%.o: runtime/%.c runtime/*.h generated/funcs.h | build/win
	$(WCC) $(WFLAGS) -g0 -Wall -c $< -o $@
win/icon.ico: build/icon.icns win/ico.py
	python3 win/ico.py build/icon.iconset $@
build/win/app.o: win/app.rc win/app.manifest win/icon.ico | build/win
	cd win && x86_64-w64-mingw32-windres app.rc -o ../$@
build/win/corum3w.exe: $(WOBJ)
	$(WCC) -o $@ $^ $(WLIBS) -mwindows -static-libgcc -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -Wl,--stack,16777216 -s
windows: build/win/corum3w.exe
	mkdir -p "$(WDIR)"
	cp build/win/corum3w.exe "$(WDIR)/Corum III.exe"
	cp $(WDLL) win/LISEZMOI.txt win/ffmpeg/LICENSE.txt "$(WDIR)/"
	mkdir -p "$(GAMES)/RECOMP_WINDOWS"
	cd build/win && zip -qrX -FS "$(WZIP)" "Corum III for Windows"

# Linux version: one self-contained AppImage, built in a Docker container (linux/Dockerfile; run `make linux-image` once).
LDIR   ?= $(GAMES)/RECOMP_LINUX
DOCKER ?= docker
LOBJ    = $(GENSRC:generated/%.c=build/linux/gen_%.o) $(addprefix build/linux/,main.o win32.o ddraw.o user.o movie.o sound.o wide.o launcher_linux.o)
LFLAGS  = $(COMMON) -g0 -I/opt/dep/include/SDL2 -I/opt/dep/include
LLIBS   = -L/opt/dep/lib -lSDL2_test -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lm -Wl,-rpath,/opt/dep/lib
linux-image:
	$(DOCKER) build --platform linux/amd64 -t corum3-linux linux
linux:
	mkdir -p build/linux "$(LDIR)"
	$(DOCKER) run --rm --platform linux/amd64 -v "$(CURDIR)":/src -w /src corum3-linux make -j4 linux-inside
	cp build/linux/Corum_III-x86_64.AppImage "$(LDIR)/"
build/linux/gen_%.o: generated/%.c runtime/recomp.h generated/funcs.h
	gcc $(LFLAGS) -w -c $< -o $@
build/linux/%.o: runtime/%.c runtime/*.h generated/funcs.h
	gcc $(LFLAGS) -Wall -Wno-misleading-indentation -Wno-unused-result -c $< -o $@
build/linux/corum3: $(LOBJ)
	gcc -s -o $@ $^ $(LLIBS)
linux-inside: build/linux/corum3
	sh linux/package.sh build/linux/corum3 build/linux/Corum_III-x86_64.AppImage
.PHONY: linux linux-image linux-inside
