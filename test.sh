#!/usr/bin/env bash
# The whole of it on the PC, from the controller's buttons to a made-up game that really runs (testes/). Needs Docker.
# out/tela-*.png: how the menu looks.
set -euo pipefail
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")"
root="$(pwd -W 2>/dev/null || pwd)"
mkdir -p out
fonts=(); [ -d /c/Windows/Fonts ] && fonts=(-v "C:/Windows/Fonts:/fonts:ro")   # (for the pictures only)
docker build -q --platform linux/amd64 -t veyra-mono-test - < docker/teste.Dockerfile >/dev/null
# (SYS_PTRACE: one process reading another's memory)
half() { docker run --rm --platform linux/amd64 --cap-add SYS_PTRACE -v "$root:/a:ro" -v "$root/out:/out" "${fonts[@]}" veyra-mono-test bash -euo pipefail -c '
  cd /a && . ./std.sh
  c="clang-18 -std=gnu11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror" asan="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
  lib=/system_ex/common_ex/lib && mkdir -p $lib /system_tmp
  mcs -nologo -t:library -out:$lib/Sce.PlayStation.PUI.dll testes/tela.cs &
  clang-18 -O1 -w testes/jogo.c -o /tmp/jogo-teste &
  $c $asan testes/menu_teste.c -o /tmp/menu-teste && /tmp/menu-teste &
  for f in $moved; do clang++-18 -fPIC $cxx -c terceiros/$f.cpp -o /tmp/$f.o & done
  # Two made-up apps to install: the second changes two files of the first.
  mkdir -p /tmp/app-1/sce_sys /tmp/app-1/assets/audio /tmp/app-2/sce_sys
  head -c 3000000 /dev/urandom > /tmp/app-1/eboot.bin; echo one > /tmp/app-1/sce_sys/param.json; : > /tmp/app-1/assets/empty; head -c 200000 /dev/zero > /tmp/app-1/assets/audio/a.wav
  head -c 1000000 /dev/urandom > /tmp/app-2/eboot.bin; echo two > /tmp/app-2/sce_sys/param.json
  for v in 1 2; do python3 app/empacotar.py /tmp/app-$v /tmp/app-$v.bin; done
  clang++-18 -std=c++20 -g -O1 -Wall -Wextra -Werror $asan testes/app_teste.cpp -lpthread -o /tmp/app-teste &
  for v in 1 2; do
    $c $asan "-DDATA=\"/tmp/d\"" "-DAPP_DATA=\"/tmp/app-$v.bin\"" "-DAPP_SIZE=$(od -An -tu4 -N4 /tmp/app-$v.bin | tr -d " ")" "-DVERSION=\"v$v\"" "-DWORK=\"/tmp/t\"" "-DMOST_HITS=(20l<<20)" -DSETTLE=1 -DCLOSED=1 -DBESIDE=1 cheats.c -lpthread -lm -o /tmp/cheats-pc-$v &
  done
  $c testes/inicio.c -rdynamic -lmonosgen-2.0 -lpthread -ldl -o /tmp/inicio-teste &
  for job in $(jobs -p); do wait $job; done
  mcs -nologo -t:library -r:$lib/Sce.PlayStation.PUI.dll -out:$lib/Sce.Vsh.ShellUI.AppSystem.dll testes/camadas.cs
  for v in 1 2; do $c -fPIC -shared -Dmain=module_main "-DVERSION=\"v$v\"" "-DICONS_IN=\"/tmp/t/icones/\"" -Iterceiros modulo.c /tmp/hde64.o /tmp/hotpatch.o /tmp/x64_relocator.o -lpthread -o /tmp/modulo-$v.so; done
  echo "built in $SECONDS s"; mkdir -p /tmp/d; case $0 in app) t="testes/app_teste.py";; *) t="testes/teste.py $0";; esac; timeout -s INT 100 python3 -u $t; echo "$SECONDS s"' "$1"; }
# The app's screen in each state, on Mesa's software OpenGL: out/app-*.png. After build.sh, which brings the kit it is drawn with.
screen() { docker run --rm --platform linux/amd64 -v hirengine-kit:/kit:ro -v hirengine-ccache:/root/.cache/ccache -v "$root:/a:ro" -v "$root/out:/out" veyra-manager-app bash -euo pipefail -c '
  export K=/kit/hui; mkdir -p /tmp/o
  compile() {
    local o=/tmp/o/$(echo "$1" | tr / _).o
    if [[ $1 == *.c ]]; then ccache clang -std=c11 -O2 -w -I"$K/src" -c "$1" -o "$o"
    else ccache clang++ -std=c++20 -O2 -Wall -DGL_GLEXT_PROTOTYPES=1 -I"$K/src" -I"$K/host" -I"$K" -c "$1" -o "$o"; fi
  }
  export -f compile
  { find "$K"/src/{core,gfx,ui,third_party} \( -name "*.cpp" -o -name "*.c" \); ls /a/testes/app_tela.cpp "$K/host/platform_host.cpp"; } | xargs -P "$(nproc)" -I{} bash -c "compile {}"
  clang++ /tmp/o/*.o -o /tmp/tela -lEGL -lGL -lpthread
  MESA_GL_VERSION_OVERRIDE=4.6 MESA_GLSL_VERSION_OVERRIDE=460 EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe /tmp/tela "$K/assets/fonts" /a/app/banner.png /out
  echo "$SECONDS s"'; }
halves="${*:-controle motor app tela}" rc=0   # (or one of them: test.sh motor)
declare -A run
for h in $halves; do if [ $h = tela ]; then screen; else half $h; fi > out/teste-$h.txt 2>&1 & run[$h]=$!; done
for h in $halves; do wait ${run[$h]} || rc=1; cat out/teste-$h.txt; done
exit $rc
