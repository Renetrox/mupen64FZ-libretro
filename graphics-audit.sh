#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    echo "Uso: $0 RUTA_ROM DIRECTORIO_NUEVO [CUADROS]" >&2
    exit 2
fi
frames=${3:-1000}
case "$frames" in
    ''|*[!0-9]*) exit 2 ;;
esac
if [ "$frames" -lt 100 ]; then exit 2; fi
rom=$(realpath -e -- "$1")
mkdir -- "$2"
output=$(realpath -- "$2")
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
cc -std=c11 -Wall -Wextra -I"$here/include" "$here/smoke.c" -L"$here/build" \
    -l:mupen64plus_fz_libretro.so -lEGL -lGL -ldl -Wl,-rpath,"$here/build" -o "$temp/capture"
export LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=1 XDG_CACHE_HOME="$temp/cache"
reference=${FZ_AUDIT_REFERENCE:-}
unset FZ_AUDIT_REFERENCE FZ_AUDIT_FRAMEBUFFER
if [ -n "$reference" ]; then reference=$(realpath -e -- "$reference"); fi
sha256sum -- "$rom" > "$output/rom.sha256"
for pair in 'Glide64 Glide64mk2' 'Gln64 GLES2N64' 'Rice Rice' 'GlideN64 GLideN64'; do
    name=${pair%% *}
    renderer=${pair#* }
    (
        for preset in Fast Accurate; do
            for api in gl gles; do
                if [ "$renderer:$api" = GLideN64:gles ]; then continue; fi
                run="$output/$name-$preset-$api"
                mkdir -p "$run/save"
                (
                    cd "$run"
                    case "$renderer:$api" in
                        GLideN64:gl) ;;
                        *:gl) export MESA_GL_VERSION_OVERRIDE=2.1 MESA_GLSL_VERSION_OVERRIDE=120 ;;
                        *:gles) export MESA_GLES_VERSION_OVERRIDE=2.0 ;;
                    esac
                    timeout 240 "$temp/capture" "$run/save" "$renderer" "$rom" "$api" "$frames" "$name-$preset"
                ) > "$run/run.log" 2>&1 || touch "$run/failed"
            done
        done
    ) &
done
wait
run="$output/GlideN64-Accurate-gl-framebuffer"
mkdir -p "$run/save"
(
    cd "$run"
    FZ_AUDIT_FRAMEBUFFER=1 timeout 240 "$temp/capture" \
        "$run/save" GLideN64 "$rom" gl "$frames" GlideN64-Accurate
) > "$run/run.log" 2>&1 || touch "$run/failed"
if [ -n "$reference" ]; then
    run="$output/ReARMed-Angrylion"
    mkdir -p "$run/save"
    (
        cd "$run"
        sha256sum -- "$reference" > core.sha256
        FZ_AUDIT_REFERENCE="$reference" timeout 240 "$temp/capture"             "$run/save" GLideN64 "$rom" gl "$frames" reference
    ) > "$run/run.log" 2>&1 || touch "$run/failed"
fi
if find "$output" -name failed -print | grep .; then exit 1; fi
