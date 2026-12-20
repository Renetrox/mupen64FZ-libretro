"""Generate the option schema and factory templates from the pinned FZ source."""
import configparser
import json
from pathlib import Path
import sys

SLOTS = 32
BOOL = "disabled enabled"
SKIP = "0 1 2 3 4 5 -1 -2 -3 -4 -5"
OPTIONS = []


def option(key, label, category, values, default="native", *, original=None,
           factory=None, section=None, parameter=None, kind="int"):
    OPTIONS.append(dict(key="fz_" + key, label=label, category=category,
                        values=values.split(), default=default, original=original,
                        factory=factory, section=section, parameter=parameter, kind=kind))


option("renderer", "Renderer", "emulation", "GLES2N64 Rice Glide64mk2 GLideN64",
       "GLES2N64", original="videoPlugin")
option("cpu", "CPU emulation", "emulation", "0 1 2", original="r4300Emulator",
       section="Core", parameter="R4300Emulator")
option("disable_expansion", "Disable Expansion Pak", "emulation", BOOL,
       original="DisableExtraMem", factory="disabled", section="Core", parameter="DisableExtraMem", kind="bool")
option("pak", "Controller Pak", "emulation", "memory rumble none", "memory")
option("frameskip", "Presentation frameskip", "emulation", "0 1 2", "0")
option("glide_skip", "Glide64 frameskip (negative = automatic)", "glide", SKIP,
       original="glide64Frameskip", factory="0", kind="skip")
option("gln_skip", "GLES2N64 frameskip (negative = automatic)", "gln", SKIP,
       original="gln64Frameskip", factory="0", kind="skip")
for key, label, original, parameter, default in (
    ("fog", "Fog", "Fog", "enable fog", "disabled"),
    ("sai", "2xSAI texture filtering", "Sai", "texture 2xSAI", "disabled"),
    ("clear", "Force screen clear", "ScreenClear", "force screen clear", "enabled"),
    ("alpha", "Alpha test", "AlphaTest", "enable alpha test", "enabled"),
    ("depth", "Depth hack", "HackDepth", "hack z", "enabled"),
):
    option("gln_" + key, label, "gln", BOOL, original="gln64" + original,
           factory=default, parameter=parameter, kind="bool")

for key, label, original, parameter, values, default, kind in (
    ("skip_frame", "Skip alternate display lists", "AutoFrameskip", "SkipFrame", BOOL, "disabled", "bool"),
    ("fog", "Fog", "Fog", "FogMethod", "0 1", "0", "int"),
    ("fast_texture", "Fast texture loading", "FastTexture", "FastTextureLoading", BOOL, "disabled", "bool"),
    ("screen_update", "Screen update mode", "ScreenUpdate", "ScreenUpdateSetting", "0 1 2 3 4 5 6 7", "4", "int"),
    ("texture_filter", "Force texture filtering (0 = automatic)", "ForceTextureFilter", "ForceTextureFilter", "0 1 2", "0", "int"),
    ("texture_enhance", "Texture enhancement", "TextureEnhancement", "TextureEnhancement", "0 1 2 3 4 5 6 7 8 9", "0", "int"),
    ("hires", "Load high-resolution textures", "HiResTextures", "LoadHiResTextures", BOOL, "enabled", "bool"),
):
    option("rice_" + key, label, "rice", values, "disabled" if key == "skip_frame" else "native",
           original="rice" + original, factory=default, section="Video-Rice", parameter=parameter, kind=kind)

# Special Glide64mk2 settings accept the database defaults unless explicitly overridden.
for parameter, values in {
    "filtering": "0 1 2", "swapmode": "0 1 2", "lodmode": "0 1 2",
    "fb_crc_mode": "0 1 2", "read_back_to_screen": "0 1 2", "stipple_mode": "0 1 2 3",
    "aspect": "0 1 2 3",
    **dict.fromkeys((
        "fog buff_clear fb_smart fb_hires fb_render detect_cpu_write alt_tex_size use_sts1_only "
        "fast_crc force_microcheck force_quad3d optimize_texrect hires_buf_clear fb_read_alpha "
        "force_calc_sphere texture_correction increase_texrect_edge decrease_fillrect_edge "
        "clip_zmax clip_zmin adjust_aspect correct_viewport zmode_compare_less old_style_adither "
        "n64_z_scale pal230 ignore_aux_copy useless_is_useless fb_read_always wrpAnisotropic"
    ).split(), "0 1"),
}.items():
    option("glide_" + parameter.lower(), parameter.replace("_", " ").capitalize(), "glide",
           values, section="Video-Glide64mk2", parameter=parameter)

for original, label, parameter, values, default in (
    ("UseNativeResolutionFactor", "Native resolution multiplier (0 = output size)", None, "0 1 2 3 4 5 6 7 8", "0"),
    ("txHiresEnable", "Load high-resolution textures", None, BOOL, "disabled"),
    ("txSaveCache", "Save texture cache", None, BOOL, "disabled"),
    ("EnableDitheringQuantization", "Dithering with color quantization", "DitheringQuantization", BOOL, "enabled"),
    ("EnableLegacyBlending", "Legacy blending", None, BOOL, "enabled"),
    ("EnableHWLighting", "Hardware lighting", None, BOOL, "disabled"),
    ("MaxAnisotropy", "Maximum anisotropy", "anisotropy", "0 2 4 8 16", "0"),
    ("EnableFragmentDepthWrite", "Fragment depth writes", None, BOOL, "disabled"),
    ("EnableInaccurateTextureCoordinates", "Fast texture coordinates", None, BOOL, "enabled"),
    ("WidescreenHack", "Aspect ratio (3 = widescreen adjustment)", "AspectRatio", "0 1 2 3", "0"),
    ("bilinearMode", "Standard bilinear filtering", None, BOOL, "disabled"),
    ("enableHalosRemoval", "Remove filtering halos", None, BOOL, "disabled"),
    ("EnableDitheringPattern", "Dithering pattern", None, BOOL, "disabled"),
    ("EnableHiresNoiseDithering", "High-resolution noise dithering", None, BOOL, "disabled"),
    ("RdramImageDitheringMode", "RDRAM dithering mode", "RDRAMImageDitheringMode", "0 1 2 3", "3"),
    ("EnableLOD", "Level of detail", None, BOOL, "enabled"),
    ("EnableCoverage", "Coverage calculation", None, BOOL, "disabled"),
    ("EnableClipping", "Software vertex clipping", None, BOOL, "enabled"),
    ("EnableNativeResTexrects", "Native-size texture rectangles", None, "0 1 2", "0"),
    ("CorrectTexrectCoords", "Texture rectangle coordinate correction", None, "0 1 2", "0"),
    ("BackgroundsMode", "Background rendering mode", None, "0 1", "0"),
    ("EnableTexCoordBounds_v2", "Bound texture rectangle coordinates", "EnableTexCoordBounds", "0 1", "1"),
    ("EnableFBEmulation", "Framebuffer emulation", None, BOOL, "enabled"),
    ("BufferSwapMode", "Framebuffer swap mode", None, "0 1 2", "2"),
    ("EnableCopyAuxiliaryToRDRAM", "Copy auxiliary buffers to RDRAM", None, BOOL, "disabled"),
    ("EnableCopyDepthToRDRAM", "Depth buffer copy mode", None, "0 1 2", "2"),
    ("EnableCopyColorFromRDRAM", "Copy color buffer from RDRAM", None, BOOL, "disabled"),
    ("EnableN64DepthCompare", "N64 depth comparison", None, "0 1 2", "0"),
    ("ForceDepthBufferClear", "Force depth buffer clear", None, BOOL, "disabled"),
    ("txFilterMode", "Texture filter", None, "0 1 2 3 4 5 6", "0"),
    ("txEnhancementMode", "Texture enhancement", None, "0 1 2 3 4 5 6 7 8 9 10 11 12 13", "0"),
    ("txDeposterize", "Texture deposterization", None, BOOL, "disabled"),
    ("txFilterIgnoreBG", "Exclude backgrounds from texture filtering", None, BOOL, "enabled"),
    ("txCacheSize", "Texture cache size (MiB)", None, "50 64 96 128 192 256 384 512 768 1024", "128"),
    ("txHiresFullAlphaChannel", "Full alpha channel for high-resolution textures", None, BOOL, "disabled"),
    ("txHresAltCRC", "Alternate CRC for high-resolution textures", None, BOOL, "disabled"),
    ("txCacheCompression", "Compress the texture cache", None, BOOL, "enabled"),
    ("txForce16bpp", "Force 16-bit high-resolution textures", None, BOOL, "disabled"),
    ("txEnhancedTextureFileStorage", "Store enhanced textures on disk", None, BOOL, "disabled"),
    ("txHiresTextureFileStorage", "Store high-resolution textures on disk", None, BOOL, "disabled"),
    ("txDump", "Dump textures to disk", None, BOOL, "disabled"),
    ("ForceGammaCorrection", "Force gamma correction", None, BOOL, "disabled"),
    ("EnableCopyColorToRDRAM", "Color buffer copy mode", None, "0 1 2 3", "0"),
):
    option("gln64_" + original.lower(), label, "gliden", values, original=original, factory=default,
           section="Video-GLideN64", parameter=parameter or original, kind="bool" if values == BOOL else "int")

option("gln64_gamma", "Gamma level (tenths)", "gliden", " ".join(map(str, range(51))),
       original="GammaCorrectionLevel", factory="10", section="Video-GLideN64",
       parameter="GammaCorrectionLevel", kind="tenths")


def main():
    source, output = map(Path, sys.argv[1:])
    original = configparser.ConfigParser(interpolation=None)
    original.optionxform = str
    with source.open() as file:
        original.read_file(file)
    renderers = dict(gln64=("GLES2N64", "gln"), glide64mk2=("Glide64mk2", "glide"),
                     rice=("Rice", "rice"), GLideN64=("GLideN64", "gliden"))
    defaults = {item["key"]: item["default"] for item in OPTIONS}
    profiles = {"defaults": defaults}
    for name in original.sections():
        source_values = original[name]
        plugin = source_values["videoPlugin"]
        if plugin not in renderers:
            continue
        renderer, category = renderers[plugin]
        values = defaults.copy()
        for item in OPTIONS:
            original_key = item["original"]
            if not original_key or item["category"] not in ("emulation", category):
                continue
            value = source_values.get(original_key, item["factory"])
            if original_key == "videoPlugin":
                value = renderer
            elif item["kind"] == "bool":
                value = "enabled" if value in ("True", "1") else "disabled"
            elif value in ("True", "False"):
                enabled = {"riceForceTextureFilter": "2", "WidescreenHack": "3"}.get(original_key, "1")
                value = enabled if value == "True" else "0"
            if value not in item["values"]:
                raise ValueError(f"{name}: {original_key}={value}")
            values[item["key"]] = value
        profiles[name] = values

    def c(value):
        return json.dumps(value) if value is not None else "NULL"

    lines = ["#ifndef FZ_PROFILE_DATA_H", "#define FZ_PROFILE_DATA_H", f"#define PROFILE_SLOTS {SLOTS}", "enum fz_option {"]
    lines += [f"    {item['key'].upper()}," for item in OPTIONS]
    lines += ["    FZ_OPTION_COUNT", "};", "#ifdef FZ_PROFILE_IMPLEMENTATION", "static const struct option_schema schema[] = {"]
    for item in OPTIONS:
        fields = [item[key] for key in ("key", "label", "category", "default", "section", "parameter")]
        vals = list(dict.fromkeys([item["default"], *item["values"]]))
        lines.append("    {" + ", ".join(map(c, fields)) + ", " + item["kind"].upper() +
                     ", {" + ", ".join(map(c, vals)) + "}},")
    lines += ["};", "static const struct factory_profile { const char *name; const char *values[FZ_OPTION_COUNT]; } factory[] = {"]
    for name, values in profiles.items():
        lines.append("    {" + c(name) + ", {" + ", ".join(map(c, values.values())) + "}},")
    lines += ["};", "#endif", "#endif"]
    (output / "profile-data.h").write_text("\n".join(lines) + "\n")
    (output / "profile-data.json").write_text(json.dumps(
        dict(slots=SLOTS, options=OPTIONS, factory=profiles), indent=2) + "\n")


if __name__ == "__main__":
    main()
