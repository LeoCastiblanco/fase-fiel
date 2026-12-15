#!/bin/bash
# Builds the full LACH installer on a Mac (same steps as .github/workflows/instalador.yml),
# for when GitHub's macOS runners are down. Usage: bash build-local.sh <output-folder>
set -e
OUT="${1:-$HOME/lach-build/instalador-out}"
W="$HOME/lach-build/instalador-work"
REPO=https://github.com/LeoCastiblanco/fase-fiel.git
mkdir -p "$W" "$OUT"
cd "$W"
[ -d repo ] || git clone -q "$REPO" repo
cd repo && git fetch -q origin && git checkout -q -f origin/claude/project-thread-w6velw && cd ..
WF=repo/.github/workflows/instalador.yml
rm -rf root && mkdir -p root/VST3
echo "plugin|commit" > "$OUT/commits.txt"
grep -E '^\s+- \{ name: ' "$WF" | while read -r line; do
  name=$(echo "$line" | sed -E 's/.*name: *([^,]+),.*/\1/')
  ref=$(echo "$line" | sed -E 's/.* ref: *([^,]+),.*/\1/')
  dir=$(echo "$line" | sed -E 's/.*dir: *([^,]+),.*/\1/')
  target=$(echo "$line" | sed -E 's/.*target: *([^ }]+).*/\1/')
  echo "=== $name ($ref, $dir, $target)"
  src="src-$name"
  if [ ! -d "$src" ]; then git -C repo worktree add -q -f "../$src" "origin/$ref" 2>/dev/null || git -C repo worktree add -q -f "../$src" "$ref"; fi
  git -C "$src" checkout -q -f "origin/$ref" 2>/dev/null || git -C "$src" checkout -q -f "$ref"
  echo "$name|$(git -C "$src" log -1 --format='%h %ci')" >> "$OUT/commits.txt"
  ( cd "$src/$dir"
    n=$(grep -rc "viewport.mouseWheelMove" Source 2>/dev/null | awk -F: '{s+=$2} END{print s+0}'); echo "help-crash check: $n"; test "$n" = 0
    sed -i '' -E 's/COMPANY_NAME "[^"]*"/COMPANY_NAME "LACH Music"/' CMakeLists.txt
    cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 >/dev/null
    cmake --build build --config Release --parallel 8 --target "${target}_VST3" >/dev/null
    for b in build/${target}_artefacts/Release/VST3/*.vst3; do
      rm -rf "$W/root/VST3/$(basename "$b")"; cp -R "$b" "$W/root/VST3/"
      codesign --force --deep --sign - "$W/root/VST3/$(basename "$b")"
      grep -q '"LACH Music"' "$W/root/VST3/$(basename "$b")/Contents/Resources/moduleinfo.json"
    done
    git checkout -q -- CMakeLists.txt )
done
ls root/VST3
want=$(grep -oE '= [0-9]+$' "$WF" | head -1 | tr -dc 0-9)
test "$(ls -d root/VST3/*.vst3 | wc -l | tr -d ' ')" = "$want"
rm -rf un payload final "LACH Music Instalador" comp.plist plugins.pkg uninstall.zip
curl -fsSL -o uninstall.zip https://github.com/LeoCastiblanco/fase-fiel/releases/download/desinstalador-descarga/LACH-Uninstall-macOS.zip
mkdir -p un && ditto -x -k uninstall.zip un
app=$(find un -maxdepth 3 -name '*.app' -type d | head -1); test -n "$app"
mkdir -p payload/Library/Audio/Plug-Ins "payload/Library/Application Support/LACH Music" payload/Applications
cp -R root/VST3 payload/Library/Audio/Plug-Ins/VST3
cp -R repo/instalador/LACH_Color "payload/Library/Application Support/LACH Music/LACH_Color"
ditto "$app" "payload/Applications/$(basename "$app")"
pkgbuild --analyze --root payload comp.plist
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" comp.plist >/dev/null 2>&1; do
  /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" comp.plist 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" comp.plist
  i=$((i+1))
done
pkgbuild --root payload --component-plist comp.plist --scripts repo/instalador/scripts \
         --identifier com.lachmusic.plugins --version 1.0 --install-location / plugins.pkg
mkdir -p final
productbuild --distribution repo/instalador/recursos/distribution.xml --resources repo/instalador/recursos \
             --package-path . "final/Instalar LACH Music.pkg"
cp repo/instalador/LEEME.txt final/LEEME.txt
mv final "LACH Music Instalador"
ditto -c -k --keepParent "LACH Music Instalador" "$OUT/LACH-Music-Instalador-macOS.zip"
ditto -c -k root/VST3 "$OUT/LACH-Plugins-VST3-macOS.zip"
shasum -a 256 "$OUT"/*.zip
cat "$OUT/commits.txt"
echo LISTO
