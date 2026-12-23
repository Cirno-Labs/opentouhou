#include "tests/test.h"
#include "thcrap/game.h"

#include "core/base/utils.h"
#include "stg/msg.h"

// Checks that game classifies each of the count names as kind.
static void M_CheckKinds(
    const THCRAP_GAME *const game, const PATCH_FILE_KIND kind,
    const char *const *const names, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        CHECK_EQ_INT(ThcrapGame_Classify(game, names[i]), kind);
    }
}

TEST(th06_patches_are_flat_files_for_v1_02h)
{
    const THCRAP_GAME *const game = &g_ThcrapGameTh06;
    CHECK_EQ_STR(game->patch_game.build, "v1.02h");
    CHECK_EQ_INT(game->patch_game.layout, PATCH_LAYOUT_FLAT);
    CHECK(ThcrapGame_GetFallback(game, "data/msg1.dat") == nullptr);
    static const char *const data[] = {
        "ecldata1.ecl", "stage1.std",  "ply00a.sht",   "msg1.dat",
        "front.anm",    "text.anm",    "replay00.anm", "title01s.anm",
        "select05.anm", "slpl00b.anm", "result03.anm", "music02.anm",
        "staff01.anm",  "front.png",   "th06logo.jpg", "end00.end",
        "musiccmt.txt", "ver0102.dat",
    };
    M_CheckKinds(game, PATCH_FILE_DATA, data, ARRAY_SIZE(data));
    static const char *const ignored[] = {
        "eff01.anm",
        "player00.anm",
        "replay01.anm",
    };
    M_CheckKinds(game, PATCH_FILE_IGNORED, ignored, ARRAY_SIZE(ignored));
}

TEST(th07_patches_keep_the_paths_of_v1_00b)
{
    const THCRAP_GAME *const game = &g_ThcrapGameTh07;
    CHECK_EQ_STR(game->patch_game.build, "v1.00b");
    CHECK_EQ_INT(game->patch_game.layout, PATCH_LAYOUT_PATHS);
    static const char *const data[] = {
        "data/ecldata1.ecl",   "data/stage7.std",
        "data/ply00as.sht",    "data/msg8.dat",
        "ecldata1.ecl",        "data/front.anm",
        "data/text.anm",       "data/title01.anm",
        "data/result00.anm",   "data/music00.anm",
        "data/staff01.anm",    "data/end00.end",
        "data/musiccmt.txt",   "data/title/th07logo.jpg",
        "data/th07_0100b.ver",
    };
    M_CheckKinds(game, PATCH_FILE_DATA, data, ARRAY_SIZE(data));
    static const char *const ignored[] = {
        "data/eff01.anm",
        "data/etama.anm",
        "data/stg1enm.anm",
        "data/face_rm00.anm",
    };
    M_CheckKinds(game, PATCH_FILE_IGNORED, ignored, ARRAY_SIZE(ignored));
}

TEST(th08_patches_keep_the_paths_of_v1_00d)
{
    const THCRAP_GAME *const game = &g_ThcrapGameTh08;
    CHECK_EQ_STR(game->patch_game.build, "v1.00d");
    CHECK_EQ_INT(game->patch_game.layout, PATCH_LAYOUT_PATHS);
    static const char *const data[] = {
        "data/ecldata1.ecl", "data/stage7.std",  "data/ply00a.sht",
        "data/msg8.dat",     "ecldata1.ecl",     "data/front.anm",
        "data/text.anm",     "data/title01.anm", "data/result00.anm",
        "data/music00.anm",  "data/staff01.anm", "data/th08_0100d.ver",
    };
    M_CheckKinds(game, PATCH_FILE_DATA, data, ARRAY_SIZE(data));
    static const char *const ignored[] = {
        "data/eff01.anm",
        "data/etama.anm",
        "data/stg1enm.anm",
    };
    M_CheckKinds(game, PATCH_FILE_IGNORED, ignored, ARRAY_SIZE(ignored));
}

TEST(th09_patches_keep_the_paths_of_v1_50a)
{
    const THCRAP_GAME *const game = &g_ThcrapGameTh09;
    CHECK_EQ_STR(game->patch_game.build, "v1.50a");
    CHECK_EQ_INT(game->patch_game.layout, PATCH_LAYOUT_PATHS);
    static const char *const data[] = {
        "pl00.ecl",       "world03.std",       "pl15.sht",
        "pl07.msg",       "pl02_match.msg",    "enemy.ecl",
        "front.anm",      "text.anm",          "title01.anm",
        "result00.anm",   "resulttext.anm",    "music00.anm",
        "staff01.anm",    "title/title00.png", "end03.end",
        "th09_0150a.ver",
    };
    M_CheckKinds(game, PATCH_FILE_DATA, data, ARRAY_SIZE(data));
    static const char *const ignored[] = {
        "pl00.anm",
        "etama.anm",
        "world05.anm",
    };
    M_CheckKinds(game, PATCH_FILE_IGNORED, ignored, ARRAY_SIZE(ignored));
}

TEST(th10_patches_keep_the_paths_of_v1_00a)
{
    const THCRAP_GAME *const game = &g_ThcrapGameTh10;
    CHECK_EQ_STR(game->patch_game.build, "v1.00a");
    CHECK_EQ_INT(game->patch_game.layout, PATCH_LAYOUT_PATHS);
    static const char *const data[] = {
        "stage01.ecl",  "stage01.std",       "st01_00.msg",    "e00.msg",
        "front.anm",    "text.anm",          "title.anm",      "title_v.anm",
        "ascii.anm",    "sig.anm",           "st01logo.anm",   "st07logo.anm",
        "musiccmt.txt", "front/front00.png", "th10_0100a.ver",
    };
    M_CheckKinds(game, PATCH_FILE_DATA, data, ARRAY_SIZE(data));
    static const char *const ignored[] = {
        "bullet.anm",
        "pl00.anm",
        "stgenm01.anm",
    };
    M_CheckKinds(game, PATCH_FILE_IGNORED, ignored, ARRAY_SIZE(ignored));
}

TEST(a_nested_path_falls_back_to_its_archive_name)
{
    // thcrap's lang_en ships data/title/th07logo.jpg flat, as "th07logo.jpg",
    // since that is the name th07.dat itself stores it by.
    const THCRAP_GAME *const games[] = {
        &g_ThcrapGameTh07,
        &g_ThcrapGameTh08,
        &g_ThcrapGameTh09,
        &g_ThcrapGameTh10,
    };
    for (size_t i = 0; i < ARRAY_SIZE(games); i++) {
        const THCRAP_GAME *const game = games[i];
        const char *const logo =
            ThcrapGame_GetFallback(game, "data/title/th07logo.jpg");
        CHECK_EQ_STR(logo, "th07logo.jpg");
        CHECK_EQ_STR(ThcrapGame_GetFallback(game, "data/msg1.dat"), "msg1.dat");
        CHECK(ThcrapGame_GetFallback(game, "msg1.dat") == nullptr);
    }
}

TEST(th08_dialogue_lines_flow_from_text_and_choice_ops)
{
    const THCRAP_MSG_FORMAT *const format = g_ThcrapGameTh08.msg_format;
    CHECK(format->is_auto_line(MSG_OP_TEXT));
    CHECK(format->is_auto_line(MSG_OP_FIRST_CHOICE));
    CHECK(format->is_auto_line(MSG_OP_SECOND_CHOICE));
    CHECK(!format->is_auto_line(MSG_OP_LINE));
    CHECK(format->is_auto_end(MSG_OP_WAIT));
    CHECK(format->is_auto_end(MSG_OP_SPEAKER));
    CHECK(!format->is_auto_end(MSG_OP_TEXT));
}
