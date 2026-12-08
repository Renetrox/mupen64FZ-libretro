/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "libretro.h"
#include "m64p_types.h"

struct fz_input {
    retro_input_state_t state;
    struct retro_rumble_interface rumble;
    unsigned devices[4];
    int pak;
};
