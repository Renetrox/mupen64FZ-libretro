/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bridge.h"
#include "m64p_plugin.h"

#define OUTPUT_RATE 48000u
static AUDIO_INFO info;
static retro_audio_sample_batch_t output;
static unsigned rate = 33600, phase;

void fz_set_audio(retro_audio_sample_batch_t callback) { output = callback; }

m64p_error PluginGetVersion(m64p_plugin_type *type, int *version,
                            int *api, const char **name, int *caps)
{
    if (type) *type = M64PLUGIN_AUDIO;
    if (version) *version = 0x010000;
    if (api) *api = 0x020000;
    if (name) *name = "FZ Libretro Audio";
    if (caps) *caps = 0;
    return M64ERR_SUCCESS;
}

int InitiateAudio(AUDIO_INFO registers) { info = registers; return 1; }

void AiDacrateChanged(int system)
{
    const unsigned clocks[] = {48681812u, 49656530u, 48628316u};
    if ((unsigned)system >= sizeof(clocks) / sizeof(clocks[0])) return;
    const unsigned next = clocks[system] / ((*info.AI_DACRATE_REG & 0x3fff) + 1);
    phase = (uint64_t)phase * next / rate;
    rate = next;
}

void AiLenChanged(void)
{
    if (!output) return;
    const unsigned bytes = *info.AI_LEN_REG;
    const unsigned start = *info.AI_DRAM_ADDR_REG;
    int16_t batch[512];
    size_t samples = 0;

    for (unsigned offset = 0; offset + 4 <= bytes; offset += 4) {
        const uint32_t packed = ((const uint32_t *)info.RDRAM)[(start + offset) / 4];
        phase += OUTPUT_RATE;
        while (phase >= rate) {
            phase -= rate;
            batch[samples++] = (int16_t)(packed >> 16);
            batch[samples++] = (int16_t)packed;
            if (samples == sizeof(batch) / sizeof(batch[0])) {
                output(batch, samples / 2);
                samples = 0;
            }
        }
    }
    if (samples) output(batch, samples / 2);
}

int RomOpen(void) { rate = 33600; phase = 0; return 1; }
void RomClosed(void) {}
void ProcessAList(void) {}
void SetSpeedFactor(int value) { (void)value; }
void VolumeUp(void) {}
void VolumeDown(void) {}
void VolumeMute(void) {}
int VolumeGetLevel(void) { return 100; }
void VolumeSetLevel(int level) { (void)level; }
const char *VolumeGetString(void) { return "Frontend"; }
