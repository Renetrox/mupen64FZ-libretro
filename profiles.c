/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "libretro.h"
#include <stdbool.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum option_type { INT, BOOL, SKIP, TENTHS };
struct option_schema {
    const char *key, *label, *category, *default_value, *section, *parameter;
    enum option_type type;
    const char *values[RETRO_NUM_CORE_OPTION_VALUES_MAX];
};
#define FZ_PROFILE_IMPLEMENTATION
#include "profile-data.h"
#include "profiles.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define ACTION_KEY "fz_profile_action"
#define PROFILE_KEY "fz_profile"
#define SLOT_KEY "fz_profile_slot"
#define FORMAT "FZPROFILE 1"
#define TEXT_SIZE 256

static retro_environment_t env;
static char folder[PATH_MAX];
static char slots[PROFILE_SLOTS][8];
static const char *base[FZ_OPTION_COUNT];
static const char *effective[FZ_OPTION_COUNT];
static enum action { IDLE, APPLY, SAVE, DUPLICATE, REMOVE, RESET, ACTION_COUNT } previous_action;
static const char *const actions[] = {"idle", "apply", "save", "duplicate", "delete", "restore"};
static const char *const action_labels[] = {
    "None", "Apply selected profile", "Save current options to slot",
    "Duplicate selected profile to slot", "Delete profile in slot", "Restore core defaults"
};

static struct retro_core_option_v2_category categories[] = {
    {"profiles", "Profiles", "Choose, apply or store an emulation profile."},
    {"emulation", "Emulation and input", NULL},
    {"gln", "GLES2N64", NULL},
    {"glide", "Glide64mk2", NULL},
    {"rice", "Rice", NULL},
    {"gliden", "GLideN64", NULL},
    {NULL, NULL, NULL}
};
static struct retro_core_option_v2_definition definitions[FZ_OPTION_COUNT + 4];
static struct retro_variable legacy[COUNT(definitions)];
static char legacy_values[COUNT(definitions) - 1][768];

static const char *get(const char *key)
{
    struct retro_variable variable = {key, NULL};
    return env(RETRO_ENVIRONMENT_GET_VARIABLE, &variable) ? variable.value : NULL;
}

static bool set(const char *key, const char *value)
{
    struct retro_variable variable = {key, value};
    return env(RETRO_ENVIRONMENT_SET_VARIABLE, &variable);
}

static void notify(const char *message)
{
    struct retro_message notice = {message, 240};
    env(RETRO_ENVIRONMENT_SET_MESSAGE, &notice);
    fprintf(stderr, "FZ: %s\n", message);
}

static const char *valid_value(size_t option, const char *value)
{
    for (size_t i = 0; value && schema[option].values[i]; ++i)
        if (!strcmp(schema[option].values[i], value)) return schema[option].values[i];
    return NULL;
}

static void define(size_t index, const char *key, const char *desc, const char *category,
                   const char *info, const char *default_value)
{
    definitions[index] = (struct retro_core_option_v2_definition){
        .key = key, .desc = desc, .category_key = category, .info = info,
        .default_value = default_value,
    };
}

void fz_profiles_register(retro_environment_t callback)
{
    env = callback;
    define(0, PROFILE_KEY, "Emulation profile", "profiles",
           "Individual options set to From profile inherit this selection. Use Apply to replace manual values.",
           factory[0].name);
    define(1, SLOT_KEY, "Destination profile slot", "profiles",
           "Used by Save, Duplicate and Delete.", slots[0]);
    define(2, ACTION_KEY, "Profile action", "profiles",
           "Resume content to run the selected action. Reload content for renderer and emulation changes.", actions[IDLE]);
    for (size_t i = 0; i < COUNT(factory); ++i)
        definitions[0].values[i] = (struct retro_core_option_value){
            factory[i].name, i == 0 ? "Core defaults" : NULL
        };
    for (size_t i = 0; i < PROFILE_SLOTS; ++i) {
        snprintf(slots[i], sizeof(slots[i]), "slot-%02zu", i + 1);
        definitions[0].values[COUNT(factory) + i].value = slots[i];
        definitions[1].values[i].value = slots[i];
    }
    for (size_t i = 0; i < ACTION_COUNT; ++i)
        definitions[2].values[i] = (struct retro_core_option_value){actions[i], action_labels[i]};
    for (size_t i = 0; i < FZ_OPTION_COUNT; ++i) {
        size_t index = i + 3;
        define(index, schema[i].key, schema[i].label, schema[i].category,
               i == FZ_FRAMESKIP ? "Takes effect during play." : "Reload content to apply changes.",
               "profile");
        definitions[index].values[0] = (struct retro_core_option_value){"profile", "From profile"};
        for (size_t v = 0; schema[i].values[v]; ++v)
            definitions[index].values[v + 1] = (struct retro_core_option_value){
                schema[i].values[v], !strcmp(schema[i].values[v], "native") ? "Plugin default" : NULL
            };
    }
    unsigned version = 0;
    if (env(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION, &version) && version >= 2) {
        struct retro_core_options_v2 options = {categories, definitions};
        /* A false reply can mean categories are unsupported but options were accepted. */
        env(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2, &options);
        return;
    }
    for (size_t i = 0; i < COUNT(legacy_values); ++i) {
        const struct retro_core_option_v2_definition *def = &definitions[i];
        char *buffer = legacy_values[i];
        size_t capacity = sizeof(legacy_values[i]);
        size_t used = (size_t)snprintf(buffer, capacity, "%s; %s", def->desc, def->default_value);
        for (size_t v = 0; used < capacity && def->values[v].value; ++v) {
            const char *value = def->values[v].value;
            if (strcmp(value, def->default_value))
                used += snprintf(buffer + used, capacity - used, "|%s", value);
        }
        legacy[i] = (struct retro_variable){def->key, buffer};
    }
    env(RETRO_ENVIRONMENT_SET_VARIABLES, legacy);
}

static int slot_index(const char *id)
{
    for (size_t i = 0; id && i < PROFILE_SLOTS; ++i)
        if (!strcmp(slots[i], id)) return (int)i;
    return -1;
}

static bool slot_path(int slot, char path[PATH_MAX])
{
    if (slot < 0 || !folder[0]) return false;
    int size = snprintf(path, PATH_MAX, "%s/%s.fzp", folder, slots[slot]);
    return size > 0 && size < PATH_MAX;
}

static bool read_slot(int slot, const char **values, char name[TEXT_SIZE])
{
    char path[PATH_MAX], line[TEXT_SIZE];
    if (!slot_path(slot, path)) return false;
    FILE *file = fopen(path, "r");
    if (!file) return false;
    memcpy(values, factory[0].values, sizeof(base));
    snprintf(name, TEXT_SIZE, "%s", slots[slot]);
    bool ok = fgets(line, sizeof(line), file) && !strncmp(line, FORMAT, sizeof(FORMAT) - 1) &&
              (line[sizeof(FORMAT) - 1] == '\n' || !strcmp(line + sizeof(FORMAT) - 1, "\r\n"));
    while (ok && fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n') && !feof(file)) {
            ok = false;
            break;
        }
        line[strcspn(line, "\r\n")] = '\0';
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = '\0';
        if (!strcmp(line, "name") && *value)
            snprintf(name, TEXT_SIZE, "%s", value);
        for (size_t i = 0; i < FZ_OPTION_COUNT; ++i) {
            if (strcmp(line, schema[i].key)) continue;
            const char *token = valid_value(i, value);
            if (token) values[i] = token;
            else ok = false;
            break;
        }
    }
    ok = ok && !ferror(file);
    fclose(file);
    return ok;
}

static bool write_slot(int slot, const char *const *values, const char *name)
{
    char path[PATH_MAX], temporary[PATH_MAX];
    if (!slot_path(slot, path)) return false;
    int size = snprintf(temporary, sizeof(temporary), "%s/.profile-XXXXXX", folder);
    if (size < 0 || (size_t)size >= sizeof(temporary)) return false;
    int fd = mkstemp(temporary);
    if (fd < 0) return false;
    FILE *file = fdopen(fd, "w");
    bool ok = false;
    if (file) {
        fprintf(file, FORMAT "\nname=%s\n", name);
        for (size_t i = 0; i < FZ_OPTION_COUNT; ++i)
            fprintf(file, "%s=%s\n", schema[i].key, values[i]);
        ok = fflush(file) == 0 && !ferror(file) && fsync(fd) == 0;
        ok = fclose(file) == 0 && ok;
        if (ok) ok = rename(temporary, path) == 0;
    } else close(fd);
    if (!ok) unlink(temporary);
    return ok;
}

static bool select_base(char name[TEXT_SIZE])
{
    const char *key = get(PROFILE_KEY);
    for (size_t i = 0; i < COUNT(factory); ++i) {
        if (!key || !strcmp(key, factory[i].name)) {
            memcpy(base, factory[i].values, sizeof(base));
            snprintf(name, TEXT_SIZE, "%s", factory[i].name);
            return true;
        }
    }
    if (read_slot(slot_index(key), base, name)) return true;
    memcpy(base, factory[0].values, sizeof(base));
    snprintf(name, TEXT_SIZE, "%s", factory[0].name);
    return false;
}

static void read_effective(void)
{
    for (size_t i = 0; i < FZ_OPTION_COUNT; ++i) {
        const char *manual = valid_value(i, get(schema[i].key));
        effective[i] = manual ? manual : base[i];
    }
}

static enum action read_action(void)
{
    const char *value = get(ACTION_KEY);
    for (size_t i = 1; value && i < ACTION_COUNT; ++i)
        if (!strcmp(value, actions[i])) return (enum action)i;
    return IDLE;
}

void fz_profiles_load(const char *save_directory)
{
    const char *root = NULL;
    if (!env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &root) || !root || !*root)
        root = save_directory;
    int size = snprintf(folder, sizeof(folder), "%s/mupen64plus-fz-profiles", root);
    if (size < 0 || (size_t)size >= sizeof(folder)) folder[0] = '\0';
    if (folder[0]) mkdir(folder, 0700);
    char name[TEXT_SIZE];
    if (!select_base(name)) notify("Selected profile is missing or invalid. Using core defaults.");
    else fprintf(stderr, "FZ: profile %s\n", name);
    read_effective();
    /* Ignore persisted commands on load. A fresh menu change is required. */
    previous_action = read_action();
    if (previous_action != IDLE && set(ACTION_KEY, actions[IDLE])) previous_action = IDLE;
}

static bool sync_options(bool restore)
{
    if (!env(RETRO_ENVIRONMENT_SET_VARIABLE, NULL)) return false;
    bool ok = !restore || set(PROFILE_KEY, factory[0].name);
    for (size_t i = 0; i < FZ_OPTION_COUNT; ++i)
        ok = set(schema[i].key, restore ? "profile" : base[i]) && ok;
    return ok;
}

bool fz_profiles_update(void)
{
    bool changed = false;
    if (!env(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &changed) || !changed) return false;
    char selected_name[TEXT_SIZE];
    bool found = select_base(selected_name);
    read_effective();
    enum action action = read_action();
    if (action == previous_action || action == IDLE) {
        previous_action = action;
        return true;
    }
    const char *id = get(SLOT_KEY);
    int slot = slot_index(id);
    if (slot < 0 && !id) slot = 0;
    if (action == APPLY || action == RESET) {
        if (action == APPLY && !found) notify("Select an existing profile before applying.");
        else if (sync_options(action == RESET)) notify("Options updated. Reload content for restart settings.");
        else notify("Frontend could not synchronize all options. Use From profile and select the desired profile.");
    } else if (action == REMOVE) {
        char path[PATH_MAX];
        notify(slot_path(slot, path) && unlink(path) == 0 ? "Profile deleted." : "Could not delete profile.");
    } else {
        const char *old[FZ_OPTION_COUNT];
        char name[TEXT_SIZE];
        if (!read_slot(slot, old, name) && slot >= 0)
            snprintf(name, sizeof(name), "%s", slots[slot]);
        bool saved = slot >= 0 && (action != DUPLICATE || found) &&
                     write_slot(slot, action == DUPLICATE ? base : effective, name);
        notify(saved ? "Profile saved." : "Could not save profile.");
    }
    previous_action = set(ACTION_KEY, actions[IDLE]) ? IDLE : action;
    select_base(selected_name);
    read_effective();
    return true;
}

const char *fz_option_value(enum fz_option option) { return effective[option]; }

bool fz_profile_configure(const char *renderer,
    bool (*write)(const char *, const char *, m64p_type, const void *))
{
    const char *category = !strcmp(renderer, "Rice") ? "rice" :
                           !strcmp(renderer, "GLideN64") ? "gliden" :
                           !strcmp(renderer, "Glide64mk2") ? "glide" : "gln";
    for (size_t i = 0; i < FZ_OPTION_COUNT; ++i) {
        const struct option_schema *option = &schema[i];
        if (!option->section || !strcmp(effective[i], "native")) continue;
        if (strcmp(option->category, "emulation") && strcmp(option->category, category)) continue;
        int value = option->type == BOOL ? !strcmp(effective[i], "enabled") : atoi(effective[i]);
        float fractional = value / 10.0f;
        m64p_type type = option->type == TENTHS ? M64TYPE_FLOAT :
                         option->type == BOOL ? M64TYPE_BOOL : M64TYPE_INT;
        const void *parameter = type == M64TYPE_FLOAT ? (const void *)&fractional : &value;
        if (!write(option->section, option->parameter, type, parameter))
            return false;
    }
    if (!strcmp(category, "glide") && strcmp(effective[FZ_GLIDE_SKIP], "native")) {
        int skip = atoi(effective[FZ_GLIDE_SKIP]), automatic = skip < 0, limit = abs(skip);
        if (!write("Video-Glide64mk2", "autoframeskip", M64TYPE_BOOL, &automatic) ||
            !write("Video-Glide64mk2", "maxframeskip", M64TYPE_INT, &limit)) return false;
    }
    return true;
}

void fz_profile_gln_options(void (*write)(const char *, int))
{
    for (size_t i = 0; i < FZ_OPTION_COUNT; ++i) {
        if (strcmp(schema[i].category, "gln") || !strcmp(effective[i], "native")) continue;
        if (schema[i].type == SKIP) {
            int skip = atoi(effective[i]);
            write("auto frameskip", skip < 0);
            write("max frameskip", abs(skip));
        } else write(schema[i].parameter, !strcmp(effective[i], "enabled"));
    }
}
