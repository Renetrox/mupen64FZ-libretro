/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "profiles.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *directory;
static const struct retro_core_option_v2_definition *options;
static const char *values[FZ_OPTION_COUNT + 3];
static bool updated, can_sync = true, legacy;
static unsigned writes;

static bool environment(unsigned command, void *data)
{
    switch (command) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = directory;
        return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        *(unsigned *)data = legacy ? 0 : 2;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
        const struct retro_core_options_v2 *v2 = data;
        assert(v2->categories && v2->categories[0].key);
        options = v2->definitions;
        for (size_t i = 0; options[i].key; ++i)
            values[i] = options[i].default_value;
        return false; /* The registration still succeeds when categories are hidden. */
    }
    case RETRO_ENVIRONMENT_SET_VARIABLES: {
        const struct retro_variable *defs = data;
        assert(legacy && strstr(defs[0].value, "Rice-Accurate"));
        assert(strstr(defs[3].value, "profile|GLES2N64"));
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE:
    case RETRO_ENVIRONMENT_SET_VARIABLE: {
        struct retro_variable *variable = data;
        if (command == RETRO_ENVIRONMENT_SET_VARIABLE && !can_sync) return false;
        if (!variable) return true;
        for (size_t i = 0; options[i].key; ++i) {
            if (strcmp(options[i].key, variable->key)) continue;
            if (command == RETRO_ENVIRONMENT_GET_VARIABLE) {
                variable->value = values[i];
                updated = false;
                return true;
            }
            for (size_t v = 0; options[i].values[v].value; ++v)
                if (!strcmp(options[i].values[v].value, variable->value)) {
                    values[i] = options[i].values[v].value;
                    ++writes;
                    updated = true;
                    return true;
                }
        }
        return false;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = updated;
        return true;
    default:
        return false;
    }
}

static void menu(const char *key, const char *value)
{
    bool supported = can_sync;
    can_sync = true; /* The frontend's own menu works independently of SET_VARIABLE. */
    struct retro_variable choice = {key, value};
    assert(environment(RETRO_ENVIRONMENT_SET_VARIABLE, &choice));
    can_sync = supported;
}

static void check(enum fz_option option, const char *value)
{
    assert(!strcmp(fz_option_value(option), value));
}

static void action(const char *value)
{
    menu("fz_profile_action", value);
    assert(fz_profiles_update());
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    directory = argv[1];
    fz_profiles_register(environment);
    menu("fz_profile", "Rice-Fast");
    fz_profiles_load(directory);
    check(FZ_RENDERER, "Rice");
    check(FZ_RICE_SKIP_FRAME, "enabled");
    action("apply");
    menu("fz_rice_skip_frame", "disabled");
    unsigned before = writes;
    assert(fz_profiles_update());
    assert(!fz_profiles_update());
    assert(writes == before);
    check(FZ_RICE_SKIP_FRAME, "disabled");

    menu("fz_profile_slot", "slot-01");
    action("save");
    menu("fz_profile_slot", "slot-02");
    action("duplicate");
    action("restore");
    check(FZ_RENDERER, "GLES2N64");

    /* Reload with freshly registered options, as after closing the core. */
    fz_profiles_register(environment);
    menu("fz_profile", "slot-01");
    fz_profiles_load(directory);
    check(FZ_RENDERER, "Rice");
    check(FZ_RICE_SKIP_FRAME, "disabled");
    menu("fz_profile", "slot-02");
    fz_profiles_load(directory);
    check(FZ_RICE_SKIP_FRAME, "enabled");

    can_sync = false;
    menu("fz_profile_slot", "slot-02");
    menu("fz_profile_action", "delete");
    fz_profiles_load(directory); /* A command persisted in .opt must not replay. */
    check(FZ_RICE_SKIP_FRAME, "enabled");
    assert(!fz_profiles_update());
    action("idle");
    action("delete");
    check(FZ_RENDERER, "GLES2N64");
    menu("fz_profile", "Gln64-Fast");
    assert(fz_profiles_update());
    check(FZ_GLN_SKIP, "-5");
    action("apply");
    check(FZ_GLN_SKIP, "-5");

    legacy = true;
    fz_profiles_register(environment);
    return 0;
}
