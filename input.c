/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bridge.h"
#include "m64p_plugin.h"

static const struct fz_input *input;

void fz_set_input(const struct fz_input *callbacks) { input = callbacks; }

m64p_error PluginGetVersion(m64p_plugin_type *type, int *version,
                            int *api, const char **name, int *caps)
{
    if (type) *type = M64PLUGIN_INPUT;
    if (version) *version = 0x010000;
    if (api) *api = 0x020100;
    if (name) *name = "FZ Libretro Input";
    if (caps) *caps = 0;
    return M64ERR_SUCCESS;
}

void InitiateControllers(CONTROL_INFO info)
{
    for (unsigned port = 0; port < 4; ++port) {
        info.Controls[port].Present = input->devices[port] != RETRO_DEVICE_NONE;
        info.Controls[port].Plugin = input->pak;
    }
}

static bool pressed(int port, unsigned id)
{
    return input->state(port, RETRO_DEVICE_JOYPAD, 0, id) != 0;
}

void GetKeys(int port, BUTTONS *keys)
{
    keys->Value = 0;
    if (!input->state || port < 0 || port >= 4) return;

    keys->A_BUTTON = pressed(port, RETRO_DEVICE_ID_JOYPAD_B);
    keys->B_BUTTON = pressed(port, RETRO_DEVICE_ID_JOYPAD_Y);
    keys->Z_TRIG = pressed(port, RETRO_DEVICE_ID_JOYPAD_L2);
    keys->L_TRIG = pressed(port, RETRO_DEVICE_ID_JOYPAD_L);
    keys->R_TRIG = pressed(port, RETRO_DEVICE_ID_JOYPAD_R);
    keys->START_BUTTON = pressed(port, RETRO_DEVICE_ID_JOYPAD_START);
    keys->U_DPAD = pressed(port, RETRO_DEVICE_ID_JOYPAD_UP);
    keys->D_DPAD = pressed(port, RETRO_DEVICE_ID_JOYPAD_DOWN);
    keys->L_DPAD = pressed(port, RETRO_DEVICE_ID_JOYPAD_LEFT);
    keys->R_DPAD = pressed(port, RETRO_DEVICE_ID_JOYPAD_RIGHT);

    const int cx = input->state(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
                               RETRO_DEVICE_ID_ANALOG_X);
    const int cy = input->state(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
                               RETRO_DEVICE_ID_ANALOG_Y);
    keys->L_CBUTTON = cx < -16384;
    keys->R_CBUTTON = cx > 16384;
    keys->U_CBUTTON = cy < -16384;
    keys->D_CBUTTON = cy > 16384;

    keys->X_AXIS = input->state(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
                               RETRO_DEVICE_ID_ANALOG_X) * 80 / 32768;
    keys->Y_AXIS = -input->state(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
                                RETRO_DEVICE_ID_ANALOG_Y) * 80 / 32768;
}

void ControllerCommand(int port, unsigned char *command)
{
    if (port < 0 || port >= 4 || !command || !input->rumble.set_rumble_state) return;
    if (command[2] == 3 && command[3] == 0xc0 && command[4] == 0x1b)
        input->rumble.set_rumble_state(port, RETRO_RUMBLE_STRONG,
                                      command[5] ? UINT16_MAX : 0);
}

int RomOpen(void) { return 1; }
void RomClosed(void)
{
    if (!input->rumble.set_rumble_state) return;
    for (unsigned port = 0; port < 4; ++port)
        input->rumble.set_rumble_state(port, RETRO_RUMBLE_STRONG, 0);
}
void ReadController(int port, unsigned char *command) { (void)port; (void)command; }
void SDL_KeyDown(int mod, int key) { (void)mod; (void)key; }
void SDL_KeyUp(int mod, int key) { (void)mod; (void)key; }
