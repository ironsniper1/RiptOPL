#ifndef __ROM_SUPPORT_H
#define __ROM_SUPPORT_H

#include "include/gamesource.h"

// The console pages. NES: every NES/*.nes on every started device, run by NES/nes.elf from the same device. SNES: the
// same with SNES/*.sfc, *.smc and SNES/snes.elf. Genesis (Mega Drive): GENESIS/*.md, *.gen, *.smd, *.bin and
// GENESIS/genesis.elf. GameBoy: GB/*.gb and *.gbc (Color games) and GB/gb.elf.
// A page is registered but hidden while there are no games for it, so it appears and disappears with them.

constexpr int ROM_NAME_MAX = 160; // longest file name listed, without its extension: the launch arguments share 256 bytes

struct rom_console_t
{
    int mode;           // the page
    const char *folder; // at the root of a device
    const char *elf;    // the emulator in it
    const char *exts[4];
    const char *saveExt;
    const char *label;     // media and format on the info page
    int title, elfMissing; // strings
    bool artByFile;        // art is ART/<file name with its extension>_COV.png, not ART/<name>_COV.png: ART is shared, and
                           // many games came out on several consoles
};

typedef struct
{
    char name[ROM_NAME_MAX + 1]; // file name without its extension: the title
    char file[ROM_NAME_MAX + 5]; // the whole file name
    short int mode;              // the device page it was found through
} rom_game_t;

class RomSource: public GameSource
{
public:
    explicit RomSource(const rom_console_t *console);

    void init(item_list_t *itemList) override;
    int needsUpdate(item_list_t *itemList) override;
    int update(item_list_t *itemList) override;
    int count(item_list_t *itemList) override;
    char *name(item_list_t *itemList, int id) override;
    int nameLength(item_list_t *itemList, int id) override;
    char *startup(item_list_t *itemList, int id) override;
    void deleteGame(item_list_t *itemList, int id) override;
    void rename(item_list_t *itemList, int id, char *newName) override;
    void launch(item_list_t *itemList, int id, config_set_t *configSet) override;
    config_set_t *config(item_list_t *itemList, int id) override;
    int image(item_list_t *itemList, char *folder, int isRelative, char *value, char *suffix, GSTEXTURE *resultTex, short psm) override;
    int textId(item_list_t *itemList) override;
    int iconId(item_list_t *itemList) override;
    int rowView(item_list_t *itemList, int id) override;
    int rowArtMode(const char *startup) override;
    void cleanUp(item_list_t *itemList, int exception) override;
    void shutdown(item_list_t *itemList) override;

    int gameCount() const { return count_; }
    int isReadOnly(int id) const;

private:
    void freeList();
    void scanDevice(int mode);
    int extLength(const char *file) const;
    const char *key(int id) const;
    int filePath(int id, char *out, int size) const;

    rom_game_t *games_ = NULL;
    const rom_console_t *console_;
    int count_ = 0;
    int room_ = 0;
    volatile int dirty_ = 1;
    char dirs_[MODE_COUNT][72] = {}; // each device's folder of games, with its closing separator
};

// mode: NES_MODE, SNES_MODE or GENESIS_MODE (isRomMode)
item_list_t *romGetObject(int mode, int initOnly);
int romGameCount(int mode);          // the page is shown only when this is not 0
int romIsReadOnly(int mode, int id); // 1 when the game is on a device that does not keep changes

#endif
