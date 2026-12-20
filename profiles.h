/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef FZ_PROFILES_H
#define FZ_PROFILES_H
#include "libretro.h"
#include "m64p_types.h"

#include "profile-data.h"

void fz_profiles_register(retro_environment_t callback);
void fz_profiles_load(const char *save_directory);
bool fz_profiles_update(void);
const char *fz_option_value(enum fz_option option);
bool fz_profile_configure(const char *renderer,
    bool (*set)(const char *, const char *, m64p_type, const void *));
void fz_profile_gln_options(void (*set)(const char *, int));
#endif
