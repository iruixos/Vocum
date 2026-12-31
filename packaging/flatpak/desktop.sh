#!/bin/sh
set -eu
prefix=$1
id=com.iruixos.Vocum
apps="$prefix/share/applications"
icons="$prefix/share/icons/hicolor"
sed "s/^Icon=vocum$/Icon=$id/" "$apps/vocum.desktop" > "$apps/$id.desktop"
rm "$apps/vocum.desktop"
mv "$icons/scalable/apps/vocum.svg" "$icons/scalable/apps/$id.svg"
install -Dm644 resources/vocum-icon.png "$icons/512x512/apps/$id.png"
install -Dm644 "packaging/flatpak/$id.metainfo.xml" "$prefix/share/metainfo/$id.metainfo.xml"
if grep -qx 'Name=Vocum' "$apps/$id.desktop"; then
    sed -i 's/<name>Vocum Beta<\/name>/<name>Vocum<\/name>/' "$prefix/share/metainfo/$id.metainfo.xml"
else
    sed -i 's/<name>Vocum<\/name>/<name>Vocum Beta<\/name>/' "$prefix/share/metainfo/$id.metainfo.xml"
fi
