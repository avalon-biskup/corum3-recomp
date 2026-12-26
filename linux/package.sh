# Runs inside the build container: puts the program and its libraries into one AppImage.
# usage: package.sh PROGRAM LAUNCHER OUTPUT
set -e
D=$(mktemp -d)
mkdir -p "$D/app/usr/bin" "$D/app/usr/lib" "$D/app/usr/share/licenses" "$D/app/usr/share/corum3"
cp "$1" "$D/app/usr/bin/corum3"
# every library of ours that the program needs, under the name it asks for
for l in $(ldd "$1" | awk '$3 ~ "^/opt/dep/" {print $3}'); do cp -L "$l" "$D/app/usr/lib/"; done
strip "$D"/app/usr/lib/*
for l in "$D"/app/usr/lib/*; do patchelf --set-rpath '$ORIGIN' "$l"; done
patchelf --set-rpath '$ORIGIN/../lib' "$D/app/usr/bin/corum3"
cp /opt/dep/*-LICENSE.txt "$D/app/usr/share/licenses/"
cp LICENSE "$D/app/usr/share/licenses/Corum-III-Recomp-LICENSE.txt"
cp linux/corum3.desktop linux/corum3.png linux/icon.bmp "$D/app/"
cp recomplauncher.json "$D/app/"
ln -s corum3.png "$D/app/.DirIcon"
cp "$2" "$D/app/AppRun"
cp assets/header.jpg /opt/launcher/Roboto-Medium.ttf "$D/app/usr/share/corum3/"
mksquashfs "$D/app" "$D/fs" -root-owned -noappend -comp zstd -quiet -no-progress
cat /opt/runtime-x86_64 "$D/fs" > "$3"
chmod +x "$3"
