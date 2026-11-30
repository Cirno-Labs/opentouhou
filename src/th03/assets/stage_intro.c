#include "th03/assets/stage_intro.h"

#include <stdio.h>
#include <string.h>

static const char *const m_Titles[9] = {
    "   夢と伝統を保守する巫女   ", " 久遠の夢に運命を任せる精神 ",
    "   魔法と紅夢からなる存在   ", "はたらきもので恋を夢見る魔女",
    "     弾幕に美を夢みる姫     ", "     夢を失った少女騒霊     ",
    "  　　　夢を探す科学        ", "　  時をかける夢幻の住人    ",
    "　  　　　夢幻伝説　　　    ",
};

static const char *const m_Names[9] = {
    "   博麗　靈夢",  "     魅 魔",      "  霧雨　魔理沙 ",
    "　　エレン",     "    小兎姫",      "カナ・アナベラル",
    "　朝倉　理香子", " 北白河　ちゆり", " 　岡崎　夢美",
};

static RESULT M_Picture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, path, allocator, out));
    FAIL_IF(
        out->width != width || out->height != height,
        "Invalid stage-intro picture geometry: %s", path);
    return OK;
}

RESULT StageIntro_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; i < 6; i++) {
        char path[16];
        snprintf(path, sizeof(path), "STNX%u.PI", (unsigned)i);
        MUST(M_Picture(
            files, path, allocator, 640, i == 0 ? 400 : 96,
            &out->backgrounds[i]));
    }
    MUST(M_Picture(files, "EN2.PI", allocator, 640, 48, &out->frame));
    for (size_t i = 0; i < 5; i++) {
        char path[16];
        snprintf(path, sizeof(path), "ENEMY%02u.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 640, 192, &out->enemies[i]));
    }
    for (size_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02u16.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 320, 16, &out->shots[i][0]));
        snprintf(path, sizeof(path), "%02uEX.PI", (unsigned)i);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        MUST(M_Picture(files, path, allocator, 320, height, &out->shots[i][1]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ST.CD2", VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, &out->numbers);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->numbers.width != 32 || out->numbers.height != 34
            || out->numbers.count != 10,
        "Invalid stage-number sprites");
    for (size_t i = 0; i < 9; i++) {
        MUST(Fonts_LoadText(font, m_Titles[i], allocator, &out->titles[i]));
        MUST(Fonts_LoadText(font, m_Names[i], allocator, &out->names[i]));
    }
    return OK;
}
