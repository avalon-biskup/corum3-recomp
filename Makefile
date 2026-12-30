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
OBJ     = $(GENSRC:generated/%.c=build/gen_%.o) build/main.o build/win32.o build/ddraw.o build/user.o build/movie.o build/sound.o build/wide.o build/pad.o
all: build/corum3
translate:
	python3 tools/recomp.py $(EXE) generated --extra extra.txt --patches patches.txt
build/corum3: $(OBJ)
	$(CC) $(MACMIN) -o $@ $^ $(SDLL)
build/gen_%.o: generated/%.c runtime/recomp.h generated/funcs.h | build
	$(CC) $(CFLAGS) -w -c $< -o $@
build/%.o: runtime/%.c runtime/*.h | build
	$(CC) $(CFLAGS) $(SDLC) -Wall -c $< -o $@
build/Launcher: $(wildcard launcher/mac/*.swift) | build
	swiftc -O -swift-version 5 -target arm64-apple-macos11.0 -o $@ $^
	strip -x $@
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
app: build/corum3 build/Launcher build/icon.icns
	mkdir -p "$(APP)/Contents/MacOS" "$(APP)/Contents/Resources"
	cp build/corum3 build/Launcher "$(APP)/Contents/MacOS/"
	strip -S "$(APP)/Contents/MacOS/corum3"   # the debug notes name this computer's folders
	cp assets/header.jpg "$(APP)/Contents/Resources/"
	cp build/icon.icns "$(APP)/Contents/Resources/icon.icns"
	cp assets/Info.plist "$(APP)/Contents/Info.plist"
	mkdir -p "$(APP)/Contents/Frameworks"
	cp mac/lib/*.dylib "$(APP)/Contents/Frameworks/"
	cp mac/*-LICENSE.txt "$(APP)/Contents/Resources/"
	cp LICENSE "$(APP)/Contents/Resources/LICENSE.txt"
	codesign --force --sign - "$(APP)/Contents/Frameworks/"*.dylib "$(APP)/Contents/MacOS/corum3"
	codesign --force --sign - "$(APP)"
	touch "$(APP)"
run: build/corum3
	-@./build/corum3 ../CORUM3   # the game always exits with code 1
test:
	python3 tests/difftest.py $(EXE)
launcher-test: build/corum3 | build
	rm -rf build/ltest; mkdir -p build/ltest/work build/ltest/src; cp tests/launcher_test.swift build/ltest/src/main.swift; cp assets/header.jpg build/ltest/; ln -s ../corum3 build/ltest/corum3
	swiftc -swift-version 5 -target arm64-apple-macos11.0 -o build/ltest/test build/ltest/src/main.swift $(filter-out launcher/mac/main.swift,$(wildcard launcher/mac/*.swift))
	RC_PAD="Test Pad,8bad,1" RC_PAD_PRESS=rightshoulder CORUM_DATA="$(CURDIR)/build/ltest/work/data" build/ltest/test "$(abspath $(dir $(EXE)))" "$(CURDIR)/build/ltest/work"
clean:
	rm -rf build
.PHONY: all windows translate run app test launcher-test clean

# Windows version, cross-compiled with Homebrew's mingw-w64; win/sdl2 and win/ffmpeg hold the Windows libraries.
WCC     = x86_64-w64-mingw32-gcc
WDIR    = build/win/Corum III for Windows
WZIP   ?= $(GAMES)/RECOMP_WINDOWS/Corum III for Windows.zip
WOBJ    = $(GENSRC:generated/%.c=build/win/gen_%.o) $(addprefix build/win/,main.o win32.o ddraw.o user.o movie.o sound.o wide.o pad.o start_win.o app.o)
WFLAGS  = $(COMMON) -std=gnu17 -Iwin/sdl2/include/SDL2 -Iwin/ffmpeg/include -DSDL_MAIN_HANDLED
WLIBS   = -Lwin/sdl2/lib -Lwin/ffmpeg/lib -lSDL2 -lavformat -lavcodec -lswscale -lswresample -lavutil -lgdi32 -lm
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
build/win/launcher.exe: launcher/win/launcher.cpp build/win/app.o
	x86_64-w64-mingw32-g++ -std=gnu++20 -O2 -Wall -municode -mwindows -static -s -o $@ $^ -lgdiplus -lbcrypt -lcomctl32 -lole32 -luuid -lshell32 -luxtheme -lgdi32
windows: build/win/corum3w.exe build/win/launcher.exe
	mkdir -p "$(WDIR)"
	cp build/win/corum3w.exe "$(WDIR)/corum3.exe"
	cp build/win/launcher.exe "$(WDIR)/Corum III.exe"
	cp assets/header.jpg "$(WDIR)/"
	cp recomplauncher.json $(WDLL) win/LISEZMOI.txt mac/SDL2-LICENSE.txt mac/FFmpeg-LICENSE.txt "$(WDIR)/"
	cp LICENSE "$(WDIR)/LICENSE.txt"
	mkdir -p "$(GAMES)/RECOMP_WINDOWS"
	cd build/win && zip -qrX -FS "$(WZIP)" "Corum III for Windows"

# Linux version: one self-contained AppImage, built in a Docker container (linux/Dockerfile; run `make linux-image` once).
LDIR   ?= $(GAMES)/RECOMP_LINUX
DOCKER ?= docker
LOBJ    = $(GENSRC:generated/%.c=build/linux/gen_%.o) $(addprefix build/linux/,main.o win32.o ddraw.o user.o movie.o sound.o wide.o pad.o start_linux.o)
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
build/linux/launcher: launcher/linux/launcher.cpp
	g++ -std=c++20 -O2 -Wall -s -static-libstdc++ -static-libgcc -I/opt/launcher -I/opt/launcher/include -I/opt/launcher/imgui -o $@ $< /opt/launcher/imgui/*.cpp $$(PKG_CONFIG_PATH=/opt/launcher/lib/pkgconfig pkg-config --static --libs sdl3)
linux-inside: build/linux/corum3 build/linux/launcher
	sh linux/package.sh build/linux/corum3 build/linux/launcher build/linux/Corum_III-x86_64.AppImage

# The three downloads of a GitHub release, in build/release, from the finished builds. Each one holds recomplauncher.json.
REL     = $(CURDIR)/build/release
release:
	rm -rf build/release; mkdir -p build/release/mac
	ditto --norsrc --noextattr "$(APP)" "$(REL)/mac/Corum III.app"
	cp recomplauncher.json build/release/mac/
	ditto -c -k --norsrc --noextattr build/release/mac build/release/Corum-III-macOS-arm64.zip
	cp "$(WZIP)" build/release/Corum-III-Windows-x64.zip
	cp "$(LDIR)/Corum_III-x86_64.AppImage" build/release/Corum-III-Linux-x86_64.AppImage
	rm -rf build/release/mac
.PHONY: linux linux-image linux-inside release
