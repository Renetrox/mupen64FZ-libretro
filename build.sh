#!/bin/sh
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$here"
revision=f3c381bcc58e4adce897aba323193d3f407e30e3
source_dir=${FZ_SOURCE:-$here/.source}
graphics_build=${FZ_GRAPHICS_BUILD:-$here/.graphics}
output=$here/build
jobs=${JOBS:-4}

if [ ! -d "$source_dir/.git" ]; then
    git init "$source_dir"
    git -C "$source_dir" fetch --depth 1 https://github.com/fzurita/mupen64plus-ae.git "$revision"
    git -C "$source_dir" checkout -b experimental/fz-libretro FETCH_HEAD
    git -C "$source_dir" submodule update --init --recursive
fi
source_dir=$(CDPATH= cd -- "$source_dir" && pwd)
test "$(git -C "$source_dir" rev-parse HEAD)" = "$revision"
python3 prepare-source.py "$source_dir"

core=$source_dir/mupen64plus-core/upstream
rsp=$source_dir/mupen64plus-rsp-hle/upstream
gfx=$source_dir/mupen64plus-video-gliden64/upstream
rice=$source_dir/mupen64plus-video-rice/upstream
glide=$source_dir/mupen64plus-video-glide64mk2/upstream
gln=$source_dir/mupen64plus-video-gln64/src
assets=$source_dir/app/src/main/assets/mupen64plus_data
make -C "$core/projects/unix" -j"$jobs" all OSD=0 KEYBINDINGS=0 OPTFLAGS="-O2 -fcommon" POSTFIX=-fz
make -C "$rsp/projects/unix" -j"$jobs" all APIDIR="$core/src/api"
cmake -S "$gfx/src" -B "$graphics_build" -DMUPENPLUSAPI=ON -DMESA=ON -DCMAKE_BUILD_TYPE=Release
cmake --build "$graphics_build" -j"$jobs"

mkdir -p "$output"
python3 generate-profiles.py "$assets/profiles/emulation.cfg" "$output"
cp manage-profiles.py "$output/"
cp "$core/projects/unix/libmupen64plus-fz.so.2.0.0" "$output/libmupen64plus-fz.so.2"
cp "$rsp/projects/unix/mupen64plus-rsp-hle.so" "$output/fz-rsp-hle.so"
cp "$graphics_build/plugin/Release/mupen64plus-video-GLideN64.so" "$output/fz-gliden64.so"
# Keep API-specific objects separate so switching APIs never reuses old objects.
for api in gl gles; do
    case "$api" in
        gl) use_gles=0; glide_desktop=1; gln_define=-DFZ_DESKTOP_GL; gl_lib=-lGL ;;
        gles) use_gles=1; glide_desktop=0; gln_define=; gl_lib=-lGLESv2 ;;
    esac
    make -C "$rice/projects/unix" -j"$jobs" all USE_GLES="$use_gles" POSTFIX="-fz-$api" APIDIR="$core/src/api"
    make -C "$glide/projects/unix" -j"$jobs" all USE_GLES="$use_gles" FZ_DESKTOP_GL="$glide_desktop" \
        FZ_BRIDGE_DIR="$here" USE_FRAMESKIPPER=1 POSTFIX="-fz-$api" APIDIR="$core/src/api"
    cp "$rice/projects/unix/mupen64plus-video-rice-fz-$api.so" "$output/fz-rice-$api.so"
    cp "$glide/projects/unix/mupen64plus-video-glide64mk2-fz-$api.so" "$output/fz-glide64mk2-$api.so"

    # FZ's portable Android source list excludes the separately listed ARMv7 assembly.
    gln_sources=$(sed -n 's|^[[:space:]]*$(SRCDIR)/\([[:alnum:]_]*\.cpp\)[[:space:]\\]*$|\1|p' "$gln/Android.mk")
    (
        cd "$gln"
        cc -O2 -fPIC -c ticks.c -o "$output/gles2n64-ticks.o"
        c++ -std=c++11 -O2 -fPIC -shared -Wl,-z,defs -fsigned-char $gln_define \
            -D__CRC_OPT -D__HASHMAP_OPT -D__TRIBUFFER_OPT -D__VEC4_OPT \
            -I"$here" -I"$core/src/api" -Wl,-version-script,video_api_export.ver \
            $gln_sources "$output/gles2n64-ticks.o" "$gl_lib" -ldl -o "$output/fz-gles2n64-$api.so"
    )
done
rm -f "$output/gles2n64-ticks.o"
cp "$core/data/mupen64plus.ini" "$output/"
cp "$assets/GLideN64.custom.ini" "$assets/RiceVideoLinux.ini" "$assets/Glide64mk2.ini" \
    "$assets/gln64.conf" "$assets/gln64rom.conf" "$output/"
mkdir -p "$output/licenses/core" "$output/licenses/rsp-hle" "$output/licenses/gliden64" \
    "$output/licenses/rice" "$output/licenses/glide64mk2" "$output/licenses/gles2n64"
cp "$source_dir/gpl-license" "$output/licenses/"
cp "$core/LICENSES" "$output/licenses/core/"
cp "$core/CREDITS" "$output/licenses/core/"
cp "$rsp/LICENSES" "$output/licenses/rsp-hle/"
cp "$gfx/LICENSE" "$output/licenses/gliden64/"
cp -R "$gfx/licenses/." "$output/licenses/gliden64/"
cp "$rice/LICENSES" "$output/licenses/rice/"
cp "$glide/LICENSES" "$output/licenses/glide64mk2/"
cp -R "$gfx/licenses/gles2n64/." "$output/licenses/gles2n64/"
for plugin in audio input; do
    cc -std=c11 -Wall -Wextra -O2 -fPIC -shared -Wl,-z,defs -Iinclude -I"$core/src/api" \
        "$plugin.c" -o "$output/fz-$plugin.so"
done
python3 video-settings.py > "$output/video-settings.h"
cc -std=c11 -Wall -Wextra -O2 -fPIC -shared -Wl,-z,defs '-Wl,-rpath,$ORIGIN' \
    -Iinclude -I"$output" -I"$core/src/api" core.c profiles.c -L"$output" -l:libmupen64plus-fz.so.2 -ldl \
    -o "$output/mupen64plus_fz_libretro.so"
cp mupen64plus_fz_libretro.info "$output/"
