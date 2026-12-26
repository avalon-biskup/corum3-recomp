# SDL2 and an FFmpeg with only the game's formats, from the official sources, into /opt/dep.
# For the launcher: SDL3 (static, for its file dialogs), Dear ImGui and stb_image into /opt/launcher.
cd /tmp
curl -fsSLO https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
curl -fsSLO https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
curl -fsSL -o /opt/runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
curl -fsSLO https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
curl -fsSL -o imgui.tar.gz https://github.com/ocornut/imgui/archive/refs/tags/v1.92.5.tar.gz
curl -fsSLO https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image.h
sha256sum -c - <<S
9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3  SDL3-3.4.18.tar.gz
0eb50fe9aeba1a51f96b5843c7f630a32ed2e9362d693c61b87e4fa870cf826d  imgui.tar.gz
dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020  stb_image.h
5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165  SDL2-2.32.10.tar.gz
1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433  ffmpeg-9.1.tar.xz
2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  /opt/runtime-x86_64
S
tar xf SDL2-2.32.10.tar.gz; tar xf ffmpeg-9.1.tar.xz
cmake -S SDL2-2.32.10 -B sdl -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/dep -DCMAKE_INSTALL_LIBDIR=lib -DSDL_STATIC=OFF -DSDL_TEST=ON -DSDL_RPATH=OFF > sdl.log
grep -E "SDL_(X11|WAYLAND|PULSEAUDIO|PIPEWIRE|ALSA|OPENGL|OPENGLES)  " sdl.log || true
make -C sdl -j6 install > /dev/null
mkdir ff; cd ff
../ffmpeg-9.1/configure --prefix=/opt/dep --enable-shared --disable-static --disable-programs --disable-doc --disable-network --disable-autodetect \
  --disable-everything --disable-avdevice --disable-avfilter --enable-demuxer=avi,ogg --enable-decoder=indeo5,msrle,msvideo1,pcm_s16le,pcm_u8,vorbis \
  --enable-protocol=file --enable-swscale --enable-swresample > /dev/null
make -j6 install > /dev/null
cp /tmp/SDL2-2.32.10/LICENSE.txt /opt/dep/SDL2-LICENSE.txt; cp /tmp/ffmpeg-9.1/COPYING.LGPLv2.1 /opt/dep/FFmpeg-LICENSE.txt
cd /tmp; tar xf SDL3-3.4.18.tar.gz; tar xf imgui.tar.gz
cmake -S SDL3-3.4.18 -B sdl3 -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/launcher -DCMAKE_INSTALL_LIBDIR=lib -DSDL_SHARED=OFF -DSDL_STATIC=ON \
  -DSDL_TEST_LIBRARY=OFF -DSDL_X11_XTEST=OFF -DSDL_AUDIO=OFF -DSDL_CAMERA=OFF -DSDL_HAPTIC=OFF -DSDL_SENSOR=OFF -DSDL_POWER=OFF -DSDL_TRAY=OFF -DSDL_GPU=OFF > sdl3.log
make -C sdl3 -j6 install > /dev/null
mkdir -p /opt/launcher/imgui; cp imgui-1.92.5/*.h imgui-1.92.5/*.cpp imgui-1.92.5/backends/imgui_impl_sdl3.* imgui-1.92.5/backends/imgui_impl_sdlrenderer3.* /opt/launcher/imgui/
cp imgui-1.92.5/misc/fonts/Roboto-Medium.ttf stb_image.h /opt/launcher/
cp SDL3-3.4.18/LICENSE.txt /opt/dep/SDL3-LICENSE.txt; cp imgui-1.92.5/LICENSE.txt /opt/dep/ImGui-LICENSE.txt
rm -rf /tmp/*
