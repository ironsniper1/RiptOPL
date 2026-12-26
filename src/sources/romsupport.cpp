/*
  The NES, SNES, Genesis and GameBoy pages. See include/romsupport.h.

  The emulators are started the way Ember is: the I/O processor is left running, so the drive stays mounted and any
  device OPL can list from can also be played from. Arguments: the game's path, "-k" (keep the I/O processor)
  and "-r=<elf>", the program to return to.
*/

#include "include/opl.h"
#include "include/oplint.h" // gBootElfName
#include "include/ioman.h"
#include "include/lang.h"
#include "include/system.h"
#include "include/host.h"
#include "include/textures.h"
#include "include/libview.h" // LIB_VIEW_ELF
#include "include/texcache.h"
#include "include/bdmsupport.h" // bdmIsReadOnlyPath
#include "include/supportbase.h"
#include "include/elfldr_args.h"
#include "include/romsupport.h"

#include <new>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

// Built on first use, like every source: nothing may run before main on the EE.
static RomSource *romInstance(int mode)
{
    static const rom_console_t consoles[] = {
        {NES_MODE, "NES", "nes.elf", {".nes", NULL}, ".sav", "NES", _STR_NES, _STR_NES_ELF_MISSING, false},
        {SNES_MODE, "SNES", "snes.elf", {".sfc", ".smc"}, ".srm", "SNES", _STR_SNES, _STR_SNES_ELF_MISSING, true},
        {GENESIS_MODE, "GENESIS", "genesis.elf", {".md", ".gen", ".smd", ".bin"}, ".srm", "Genesis", _STR_GENESIS, _STR_GENESIS_ELF_MISSING, true},
        {GB_MODE, "GB", "gb.elf", {".gb", ".gbc"}, ".sav", "GameBoy", _STR_GB, _STR_GB_ELF_MISSING, true},
    };
    constexpr int COUNT = sizeof(consoles) / sizeof(consoles[0]);
    alignas(RomSource) static unsigned char storage[COUNT][sizeof(RomSource)];
    static RomSource *instances[COUNT] = {};
    int i = 0;

    while (i < COUNT - 1 && consoles[i].mode != mode)
        i++;
    if (instances[i] == NULL)
        instances[i] = new (storage[i]) RomSource(&consoles[i]);
    return instances[i];
}

item_list_t *romGetObject(int mode, int initOnly)
{
    if (initOnly && !romInstance(mode)->enabled)
        return NULL;
    return romInstance(mode);
}
int romGameCount(int mode) { return romInstance(mode)->gameCount(); }
int romIsReadOnly(int mode, int id) { return romInstance(mode)->isReadOnly(id); }

// Rescans follow the other devices' (menuDeferredUpdate marks these pages dirty), so there is no refresh delay of its own.
RomSource::RomSource(const rom_console_t *console)
    : GameSource(console->mode, -1, MODE_FLAG_NO_COMPAT | MODE_FLAG_NO_UPDATE, MENU_MIN_INACTIVE_FRAMES, MENU_UPD_DELAY_NOUPDATE, GameSource::OMIT_PREFIX | GameSource::OMIT_GAME | GameSource::OMIT_CHECK_VMC | GameSource::CAP_ROW_VIEW)
    , console_(console)
{
}

void RomSource::init(item_list_t *itemList)
{
    LOG("ROMSUPPORT %s Init\n", console_->folder);
    delay = gArtDelay;
    dirty_ = 1;
    enabled = 1;
}

int RomSource::needsUpdate(item_list_t *itemList)
{
    int update = dirty_;

    dirty_ = 0;
    if (host::library().consumeDirty(console_->mode))
        update = 1;
    return update;
}

void RomSource::freeList()
{
    free(games_);
    games_ = NULL;
    count_ = room_ = 0;
}

// The length of a file name's extension, or 0 when the file is not a game for this console
int RomSource::extLength(const char *file) const
{
    int len = (int)strlen(file);

    for (const char *ext : console_->exts)
        if (ext != NULL && len > (int)strlen(ext) && strcasecmp(file + len - strlen(ext), ext) == 0)
            return (int)strlen(ext);
    return 0;
}

void RomSource::scanDevice(int mode)
{
    item_list_t *device = host::app().page(mode);
    char path[sizeof(dirs_[0])];
    struct dirent *entry;
    DIR *dir;

    dirs_[mode][0] = '\0';
    // HTTP is a catalogue without a file system; its prefix is another device's
    if (isRomMode(mode) || mode == HTTP_MODE || device == NULL || !device->enabled || !gsOf(device)->hasPrefix())
        return;
    const char *prefix = gsOf(device)->prefix(device);
    if (prefix == NULL || prefix[0] == '\0') // no device there: a bare "NES" would name OPL's own folder (#253)
        return;

    // "mass0:NES" -> "mass0:/NES": the emulator derives its own folder from this path
    const char *colon = strchr(prefix, ':');
    const char *root = (colon != NULL && colon[1] != '/' && colon[1] != '\\') ? "/" : "";
    int devLen = colon != NULL ? (int)(colon - prefix) + 1 : 0;
    if ((unsigned int)snprintf(path, sizeof(path), "%.*s%s%s%s", devLen, prefix, root, prefix + devLen, console_->folder) >= sizeof(path) - 1)
        return;
    if ((dir = opendir(path)) == NULL)
        return;
    snprintf(dirs_[mode], sizeof(dirs_[mode]), "%s%c", path, mode == ETH_MODE ? '\\' : '/');

    while ((entry = readdir(dir)) != NULL) {
        int ext = extLength(entry->d_name), len = (int)strlen(entry->d_name) - ext;
        if (ext == 0 || len > ROM_NAME_MAX || entry->d_name[0] == '.' || entry->d_type == DT_DIR)
            continue;
        if (count_ == room_) {
            int room = room_ ? room_ * 2 : 64;
            rom_game_t *grown = static_cast<rom_game_t *>(realloc(games_, room * sizeof(rom_game_t)));
            if (grown == NULL) {
                LOG("ROMSUPPORT out of memory after %d games\n", count_);
                break;
            }
            games_ = grown;
            room_ = room;
        }
        rom_game_t *game = &games_[count_++];
        snprintf(game->name, sizeof(game->name), "%.*s", len, entry->d_name);
        snprintf(game->file, sizeof(game->file), "%s", entry->d_name);
        game->mode = mode;
    }
    closedir(dir);
}

int RomSource::update(item_list_t *itemList)
{
    // The art worker looks games up in the list that is about to be freed
    cacheAbortMmceImageLoadsTimed(500);
    (void)cacheCancelPendingImageLoadsTimed(500);

    freeList();
    for (int mode = 0; mode < MODE_COUNT; mode++)
        scanDevice(mode);

    // The page exists only while there is something on it
    if (owner != NULL)
        static_cast<opl_io_module_t *>(owner)->menuItem.visible = count_ > 0;
    LOG("ROMSUPPORT %d %s games\n", count_, console_->folder);
    return count_;
}

int RomSource::count(item_list_t *itemList) { return count_; }

char *RomSource::name(item_list_t *itemList, int id)
{
    return id >= 0 && id < count_ ? games_[id].name : const_cast<char *>("");
}
int RomSource::nameLength(item_list_t *itemList, int id) { return ROM_NAME_MAX + 1; }

// What a game's art is named after, and what tells it from the page's other games
const char *RomSource::key(int id) const { return console_->artByFile ? games_[id].file : games_[id].name; }
char *RomSource::startup(item_list_t *itemList, int id)
{
    return const_cast<char *>(id >= 0 && id < count_ ? key(id) : "");
}

int RomSource::filePath(int id, char *out, int size) const
{
    if (id < 0 || id >= count_)
        return 0;
    const rom_game_t *game = &games_[id];
    return snprintf(out, size, "%s%s", dirs_[game->mode], game->file) < size;
}

int RomSource::isReadOnly(int id) const
{
    char path[256];
    return filePath(id, path, sizeof(path)) && bdmIsReadOnlyPath(path);
}

void RomSource::deleteGame(item_list_t *itemList, int id)
{
    char path[256];

    // The save in the SAVES folder stays: it is the player's, and a new copy of the game picks it up again
    if (filePath(id, path, sizeof(path)))
        unlink(path);
    dirty_ = 1;
}

void RomSource::rename(item_list_t *itemList, int id, char *newName)
{
    char from[256], to[256];

    if (!filePath(id, from, sizeof(from)) || newName[0] == '\0' || strlen(newName) > (size_t)ROM_NAME_MAX)
        return;
    const rom_game_t *game = &games_[id];
    const char *dir = dirs_[game->mode];
    const char sep = game->mode == ETH_MODE ? '\\' : '/';

    if (snprintf(to, sizeof(to), "%s%s%s", dir, newName, game->file + strlen(game->name)) >= (int)sizeof(to))
        return;
    if (::rename(from, to) == 0) {
        // The save is named after the game
        snprintf(from, sizeof(from), "%sSAVES%c%s%s", dir, sep, game->name, console_->saveExt);
        snprintf(to, sizeof(to), "%sSAVES%c%s%s", dir, sep, newName, console_->saveExt);
        ::rename(from, to);
    }
    dirty_ = 1;
}

void RomSource::launch(item_list_t *itemList, int id, config_set_t *configSet)
{
    char game[256], elf[128], back[8 + sizeof(gBootDir) + sizeof(gBootElfName)];
    char keep[] = "-k";
    char *argv[4];
    int argc = 0;

    if (!filePath(id, game, sizeof(game))) {
        host::ui().msgBox(_l(_STR_ERR_FILE_INVALID), 0, NULL);
        return;
    }
    snprintf(elf, sizeof(elf), "%s%s", dirs_[games_[id].mode], console_->elf);
    int fd = open(elf, O_RDONLY);
    if (fd < 0) {
        host::ui().missingFile(_l(console_->elfMissing), elf);
        return;
    }
    close(fd);

    argv[argc++] = elf;
    argv[argc++] = game;
    argv[argc++] = keep;
    if (!elfldrArgsFit(elf, argc, argv, NULL, NULL)) {
        host::ui().msgBox(_l(_STR_ERR_FILE_INVALID), 0, NULL);
        return;
    }
    // Return to OPL on exit when its path is known and still fits. pfs: is a mount, not a lasting name.
    if (gBootElfName[0] != '\0' && gBootDir[0] != '\0' && strncasecmp(gBootDir, "pfs", 3) != 0) {
        const char last = gBootDir[strlen(gBootDir) - 1];
        const char *join = (last == '/' || last == '\\') ? "" : (strchr(gBootDir, '\\') != NULL ? "\\" : "/");
        snprintf(back, sizeof(back), "-r=%s%s%s", gBootDir, join, gBootElfName);
        argv[argc] = back;
        if (elfldrArgsFit(elf, argc + 1, argv, NULL, NULL))
            argc++;
    }

    // Everything used below is on the stack: deinit frees the list. The mounts stay, the controller
    // session ends (the emulator opens its own), as for an ordinary app that keeps the I/O processor.
    host::app().deinit(UNMOUNT_EXCEPTION | KEEPIOP_EXCEPTION | APP_PAD_END_EXCEPTION, IO_MODE_SELECTED_ALL_SPARE);
    if (sysLoadELFKeepIOP(elf, "", argc, argv) < 0)
        exit(0); // the menu is already gone
}

config_set_t *RomSource::config(item_list_t *itemList, int id)
{
    char path[256], size[16];
    config_set_t *config;

    if (!filePath(id, path, sizeof(path)) || (config = configAlloc(0, NULL, NULL)) == NULL)
        return NULL;
    configSetStr(config, CONFIG_ITEM_NAME, games_[id].name);
    configSetStr(config, CONFIG_ITEM_LONGNAME, games_[id].name);
    configSetStr(config, CONFIG_ITEM_STARTUP, path);
    configSetStr(config, CONFIG_ITEM_MEDIA, console_->label);
    configSetStr(config, CONFIG_ITEM_FORMAT, console_->label);
    float mb = 0.0f;
    if (sbConfigStatSizeEnabled()) {
        int fd = open(path, O_RDONLY);
        if (fd >= 0) {
            mb = lseek(fd, 0, SEEK_END) / (1024.0f * 1024.0f);
            close(fd);
        }
    }
    snprintf(size, sizeof(size), "%.2f", mb);
    configSetStr(config, CONFIG_ITEM_SIZE, size);
    return config;
}

int RomSource::rowArtMode(const char *startup)
{
    for (int i = 0; startup != NULL && i < count_; i++)
        if (!strcmp(key(i), startup))
            return games_[i].mode;
    return -1;
}

// ART/<key>_COV.png and so on, on the device the game is on
int RomSource::image(item_list_t *itemList, char *folder, int isRelative, char *value, char *suffix, GSTEXTURE *resultTex, short psm)
{
    if (!isRelative) { // a theme's own picture, not a game's
        char path[256];
        snprintf(path, sizeof(path), "%s%s_%s", folder, value, suffix);
        return texDiscoverArt(resultTex, path);
    }
    int mode = rowArtMode(value);
    return mode < 0 ? -1 : oplGetAppImageByMode(mode, folder, isRelative, value, suffix, resultTex, psm);
}

int RomSource::textId(item_list_t *itemList) { return console_->title; }
int RomSource::iconId(item_list_t *itemList) { return APP_ICON; }
int RomSource::rowView(item_list_t *itemList, int id) { return LIB_VIEW_ELF; } // neither a PS2 nor a PS1 disc

// These may be called without init()
void RomSource::cleanUp(item_list_t *itemList, int exception)
{
    if (enabled)
        freeList();
}
void RomSource::shutdown(item_list_t *itemList)
{
    if (enabled)
        freeList();
}
