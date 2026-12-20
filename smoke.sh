#!/bin/sh
set -eu
cd "$(dirname "$0")"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Iinclude smoke.c -Lbuild -l:mupen64plus_fz_libretro.so \
    -lEGL -lGL -ldl -Wl,-rpath,"$PWD/build" -o "$temp/smoke"
source_dir=${FZ_SOURCE:-$PWD/.source}
cc -std=c11 -Wall -Wextra -Iinclude -Ibuild -I"$source_dir/mupen64plus-core/upstream/src/api" \
    profiles-test.c profiles.c -o "$temp/profiles-test"
"$temp/profiles-test" "$temp"
export LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=1 XDG_CACHE_HOME="$temp/cache"
timeout 120 "$temp/smoke" "$temp"
rom="$source_dir/app/src/main/assets/mupen64plus_data/m64p_test_rom.v64"
for renderer in Rice GLES2N64 Glide64mk2; do
    MESA_GL_VERSION_OVERRIDE=2.1 MESA_GLSL_VERSION_OVERRIDE=120 \
        timeout 120 "$temp/smoke" "$temp" "$renderer" "$rom" gl
    MESA_GL_VERSION_OVERRIDE=2.1 MESA_GLSL_VERSION_OVERRIDE=120 \
        MESA_EXTENSION_OVERRIDE=-GL_ARB_framebuffer_object \
        timeout 120 "$temp/smoke" "$temp" "$renderer" "$rom" gl
    MESA_GLES_VERSION_OVERRIDE=2.0 \
        timeout 120 "$temp/smoke" "$temp" "$renderer" "$rom" gles
done
