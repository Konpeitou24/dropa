#!/usr/bin/env bash
# build.bat の後で、Microsoft Store に出す MSIX を作る(署名は Store がする)。出力: DropaStudio-<版>.msix
set -euo pipefail
version=${1:-$(tr -d '\r\n' < VERSION)}
IFS=. read -r major minor patch <<< "${version%%-*}"
# Store の版番号は先頭に 0 を使えず、4つ目は Store が使うので、先頭に 1 を足して末尾は 0 にする
store="$((major + 1)).$minor.$patch.0"
rm -rf obj/msix
mkdir -p obj/msix/Assets
cp -r bin/Dropa.exe bin/ui bin/effects bin/LICENSE.txt bin/LICENSE-EXCEPTION.txt bin/THIRD-PARTY-LICENSES.txt obj/msix/
cp packaging/assets/*.png obj/msix/Assets/
sed "s/{VERSION}/$store/" packaging/AppxManifest.xml > obj/msix/AppxManifest.xml
makeappx=$(ls "/c/Program Files (x86)/Windows Kits/10/bin/"*/x64/makeappx.exe | sort -V | tail -1)
MSYS2_ARG_CONV_EXCL='*' "$makeappx" pack /o /d 'obj\msix' /p "DropaStudio-$version.msix"
