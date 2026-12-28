#include "th01/assets/loaders/gameplay.h"

#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/pictures.h"
#include "th01/assets/loaders/route_select.h"
#include "th01/boss.h"
#include "th01/item_pool.h"
#include "th01/miss.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"

#define M_LOAD(name, loader, out)                                              \
    do {                                                                       \
        READER asset_reader;                                                   \
        MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &asset_reader));             \
        const RESULT asset_result = loader(&asset_reader, allocator, out);     \
        Reader_Close(&asset_reader);                                           \
        MUST(asset_result);                                                    \
    } while (false)

static RESULT M_Fonts(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    GAMEPLAY_ASSETS *const out)
{
    MUST(Hud_LoadFont(font, allocator, &out->hud_font));
    MUST(ItemPool_LoadFont(font, allocator, &out->item_font));
    MUST(StageBonus_LoadFont(font, allocator, &out->bonus_font));
    MUST(RouteSelectAssets_LoadFont(font, allocator, &out->route_font));
    return FontAssets_LoadGameText(
        font,
        "0123456789０１２３４５６７８９ "
        "STAGEHARRYUP東方★靈異伝ＰＡＵＳＥ再開終了本当にしちゃうの？　うそ"
        "ですぅはいっ●ｃｏｎｔｉｎｕｅＹｅｓＮｏ",
        allocator, &out->menu_font);
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    *out = (GAMEPLAY_ASSETS) {};
    for (uint8_t i = 0; i < STAGE_GROUP_COUNT; i++) {
        MUST(StageAssets_LoadGroup(files, i, allocator, &out->groups[i]));
        const char *const background = out->groups[i].background;
        MUST(Pictures_Load(
            files, background, VFS_IN_MEMORY, allocator, &out->backgrounds[i]));
    }
    M_LOAD("STG.PTN", SpriteAssets_LoadPtn, &out->stage);
    M_LOAD("STG_B.PTN", SpriteAssets_LoadPtn, &out->boss_stage);
    M_LOAD("MIKO.PTN", SpriteAssets_LoadPtn, &out->miko);
    M_LOAD("MIKO_AC.BOS", SpriteAssets_LoadBos, &out->miko_ac);
    M_LOAD("MIKO_AC2.BOS", SpriteAssets_LoadBos, &out->miko_ac2);
    M_LOAD("MASK.GRF", SpriteAssets_LoadGrf, &out->hud);
    MUST(Bomb_LoadAssets(files, allocator, &out->bomb));
    for (BOSS boss = BOSS_SINGYOKU; boss < BOSS_COUNT; boss++) {
        const BOSS_OPPONENT *const opponent = Boss_GetOpponent(boss);
        void *const assets = Allocator_AllocZ(allocator, opponent->assets_size);
        MUST(opponent->load_assets(files, allocator, assets));
        out->bosses[boss] = assets;
    }
    MUST(StageBonus_LoadTotalAssets(files, allocator, &out->total));
    MUST(SpriteAssets_LoadPellets(files, allocator, &out->pellets));
    MUST(ShootoutLaserPool_LoadAssets(files, allocator, &out->lasers));
    MUST(StageBonus_LoadAssets(files, allocator, &out->bonus));
    MUST(Invincibility_LoadAssets(files, &out->invincibility));
    MUST(M_Fonts(font, allocator, out));
    MUST(Data_LoadMusic(files, allocator, &out->music));
    MUST(Data_LoadEffects(files, allocator, &out->effects));
    const PLAYER_SPRITES player = {
        .miko = &out->miko,
        .miko_ac = &out->miko_ac,
        .miko_ac2 = &out->miko_ac2,
    };
    MUST(Player_ValidateSprites(&player));
    MUST(Miss_ValidateSprites(&out->miko, &out->stage));
    MUST(StageObjects_ValidateSprites(&out->stage, 0));
    MUST(StageObjects_ValidateSprites(&out->boss_stage, 4));
    MUST(Stage_ValidateScoreFont(&out->hud_font));
    MUST(Hud_ValidateAssets(&out->hud, &out->stage, &out->hud_font));
    MUST(ItemPool_ValidateAssets(&out->stage, &out->item_font));
    MUST(ShotPool_ValidateSprites(&out->stage));
    MUST(ShotPool_ValidateSprites(&out->boss_stage));
    const ROUTE_SELECT_ASSETS route = {
        .font = &out->route_font,
        .stage = &out->stage,
        .makai = &out->groups[1],
        .jigoku = &out->groups[2],
    };
    MUST(RouteSelectAssets_Validate(&route));
    MUST(StageBonus_ValidateAssets(out->bonus, &out->bonus_font));
    return OK;
}
