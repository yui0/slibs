#!/bin/sh
# gdk-pixbuf-csource / gdk-pixbuf-pixdata: round trip and output shape.
set -e
B=${1:-build}
T=$B/gdk-tools
rm -rf "$T"; mkdir -p "$T"
export LD_LIBRARY_PATH="$B${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# 3x2 RGBA PNG
echo 'iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAYAAACddGYaAAAAI0lEQVR4nGNgYDjxP4DhxPUFDCfWMzBUnPgfUHHi+oKKE+sBly0NAyxtHlsAAAAASUVORK5CYII=' | base64 -d > "$T/t.png"
"$B/gdk-pixbuf-csource" --raw --struct --name=img "$T/t.png" > "$T/raw.c"
grep -q 'static const GdkPixdata img = {' "$T/raw.c"
"$B/gdk-pixbuf-csource" --extern --stream --name=s "$T/t.png" | grep -q 'const guint8 s\[\]'
"$B/gdk-pixbuf-csource" --macros --name=m "$T/t.png" | grep -q '#define M_WIDTH (3)'
"$B/gdk-pixbuf-pixdata" -r "$T/t.png" "$T/t.pixdata"
"$B/gdk-pixbuf-pixdata" "$T/t.pixdata" "$T/back.png"
"$B/gdk-pixbuf-csource" --raw --struct --name=img "$T/back.png" | cmp - "$T/raw.c"
echo "gdk tools ok"
