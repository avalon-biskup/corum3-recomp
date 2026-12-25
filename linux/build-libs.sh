# SDL2 and an FFmpeg with only the game's formats, from the official sources, into /opt/dep.
cd /tmp
curl -fsSLO https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
curl -fsSLO https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
curl -fsSL -o /opt/runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
sha256sum -c - <<S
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
rm -rf /tmp/*
