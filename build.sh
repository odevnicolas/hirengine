#!/usr/bin/env bash
# out/hirEngine.elf, for an ELF loader on port 9021: the service (cheats.c) with the home screen's module and the Media app inside.
# The app has a copy of the service in it, to start by itself. Needs Docker; the first time brings ps5-homebrew-ui and the PS5
# toolkits, which takes a while. test.sh checks it on the PC.
set -euo pipefail
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")"
root="$(pwd -W 2>/dev/null || pwd)"
title=PPSA97244   # (instalar.h has it too)
mkdir -p out
docker build -q --platform linux/amd64 -t veyra-manager-servico - < docker/ps5.Dockerfile >/dev/null
docker build -q --platform linux/amd64 -t veyra-manager-app - < docker/app.Dockerfile >/dev/null

# service <name> [with the app]
service() { docker run --rm --platform linux/amd64 -v "$root:/a:ro" -v "$root/out:/out" -e TITLE="$title" veyra-manager-servico bash -euo pipefail -c '
  cd /a && . ./std.sh
  # What tells a module of another version, still in the home screen, from this one.
  version=$(cat modulo.c menu.h icones.h icones/*.png entrada.h terceiros/*.cpp | sha256sum | cut -c1-8)
  P=$PS5_PAYLOAD_SDK/bin app=()
  ps5="-march=znver2 -fPIC -ffunction-sections -fdata-sections" c="-std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unreachable-code-generic-assoc"
  for f in $moved; do $P/prospero-clang++ $ps5 $cxx -c terceiros/$f.cpp -o /tmp/$f.o & done
  for f in elfldr pt; do $P/prospero-clang $ps5 -std=gnu11 -O2 -w -Iterceiros -c terceiros/$f.c -o /tmp/$f.o & done
  for job in $(jobs -p); do wait $job; done
  $P/prospero-clang $ps5 $c "-DVERSION=\"$version\"" -Iterceiros modulo.c /tmp/hde64.o /tmp/hotpatch.o /tmp/x64_relocator.o -Wl,--gc-sections -o /tmp/modulo.elf
  $P/prospero-strip --strip-debug /tmp/modulo.elf
  test "$(grep -c "HIR-ENGINE---01" -a /tmp/modulo.elf)" = 1
  if [ -n "${2:-}" ]; then
    grep -q "define TITLE  \"$TITLE\"" instalar.h
    python3 app/empacotar.py "/out/$TITLE" /tmp/app.bin
    app=("-DAPP_DATA=\"/tmp/app.bin\"" "-DAPP_SIZE=$(od -An -tu4 -N4 /tmp/app.bin | tr -d " ")")
  fi
  $P/prospero-clang $ps5 $c "-DVERSION=\"$version\"" "-DMODULE_FILE=\"/tmp/modulo.elf\"" "${app[@]}" -Iterceiros cheats.c /tmp/elfldr.o /tmp/pt.o -Wl,--gc-sections -lSceSystemService -o /tmp/$1.elf
  $P/prospero-strip --strip-debug /tmp/$1.elf
  for f in modulo $1; do
    llvm-nm-18 -D --undefined-only /tmp/$f.elf | sed "s/.* //" | sort > /tmp/$f.txt
    echo "== $f"; tr "\n" " " < /tmp/$f.txt; echo; llvm-readelf-18 -d /tmp/$f.elf | grep NEEDED
  done
  for f in open write mkdir chmod fchmod fsync rename unlink rmdir stat; do grep -qx "$f" /tmp/$1.txt || [ "$f" = rmdir -a -z "${2:-}" ] || { echo "$f is not from the console (instalar.h)"; exit 1; }; done
  cp /tmp/$1.elf /out/ && echo "version $version" && ls -l /out/$1.elf' _ "$@"; }

service servico >/dev/null

docker run --rm --platform linux/amd64 -e KIT_COMMIT=a8a6346ff37b9da06a9945e7c2237dd2a6ed6c40 -e TITLE="$title" \
  -v hirengine-kit:/kit -v hirengine-ccache:/root/.cache/ccache -v "$root/out:/out" -v "$root/app:/app:ro" -v "$root/LICENSE:/LICENSE:ro" \
  veyra-manager-app bash -euo pipefail -c '
    test -d /kit/hui/.git || git clone -q https://github.com/BlackBearRevived/ps5-homebrew-ui /kit/hui
    cd /kit/hui
    git checkout -q --force "$KIT_COMMIT" && git clean -qfdx -e .deps
    cp /app/main.cpp /app/motor.hpp /app/tela.hpp src/
    # One sound set and two fonts; not the kit'"'"'s songs or showcase artwork.
    find assets -mindepth 1 -maxdepth 1 ! -name fonts ! -name audio -exec rm -rf {} +
    rm -rf assets/audio/music && find assets/audio/sfx -mindepth 1 -maxdepth 1 ! -name glass -exec rm -rf {} +
    find assets/fonts -type f ! -name "inter-regular.huifont" ! -name "inter-semibold.huifont" ! -name "Inter-LICENSE.txt" -delete
    clang++ -std=c++20 -O2 -w tools/font-baker/bake_font.cpp -o /tmp/bake_font
    /tmp/bake_font third_party/fonts/Inter-Regular.ttf assets/fonts/inter-regular.huifont 56 8 2048 european >/dev/null &
    /tmp/bake_font third_party/fonts/Inter-SemiBold.ttf assets/fonts/inter-semibold.huifont 56 8 2048 european >/dev/null & wait
    rm -f sce_sys/*-source.png sce_sys/pic0.dds sce_sys/pic1.dds sce_sys/snd0.at9
    cp /app/icon0.png sce_sys/icon0.png
    cp /app/banner.png assets/banner.png && cp /out/servico.elf assets/hirEngine.elf && mkdir -p assets/licenses && cp /LICENSE assets/licenses/GPL-3.0.txt
    TITLE_ID="$TITLE" APP_NAME=hirEngine CONTENT_SUFFIX=HIRENGINE0000000 APP_CATEGORY=media make init
    # Memory set aside for a game, which this app never asks for (no sceKernel*Amm* call): a media app has far less.
    python3 -c "import json; p=\"sce_sys/param.json\"; d=json.load(open(p)); d.pop(\"amm\"); d.pop(\"kernel\"); json.dump(d, open(p, \"w\"), indent=2)"
    make deps && make app
    cp /app/pic1.dds "dist/$TITLE/sce_sys/pic1.dds"   # (after the kit, which takes it only with a pic0.dds)
    grep -q "\"applicationCategoryType\": 65536" "dist/$TITLE/sce_sys/param.json" && ! grep -qE "\"(amm|kernel)\"" "dist/$TITLE/sce_sys/param.json" && cmp /out/servico.elf "dist/$TITLE/assets/hirEngine.elf"
    rm -rf "/out/$TITLE" && cp -r "dist/$TITLE" "/out/$TITLE"
  ' > out/app.txt 2>&1 || { tail -40 out/app.txt; exit 1; }

service hirEngine app
