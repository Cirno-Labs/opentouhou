#include "th01/assets/loaders/name_entry.h"

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/video.h"

#include <string.h>

RESULT NameEntryAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const HIGH_SCORES *const high_scores, const ALLOCATOR *const allocator,
    NAME_ENTRY_ASSETS *const out)
{
    *out = (NAME_ENTRY_ASSETS) {};
    READER reader;
    MUST(Vfs_Open(files, "GAME_O.GRP", VFS_IN_MEMORY, &reader));
    const RESULT image = Pi_Load(&reader, allocator, &out->gameover);
    Reader_Close(&reader);
    MUST(image);
    FAIL_IF(
        out->gameover.width != VIDEO_WIDTH
            || out->gameover.height != VIDEO_HEIGHT,
        "GAME_O.GRP must be a 640 by 400 image");
    char code_points[8192] =
        "東方靈異伝　強者の記録イージーノーマルハードルナティック"
        "霊位名前得点ステージ・ルート靈神太元帥明王天仙地人女陰陽師媒修業者"
        "＿＿＿＿＿＿＿＿魔界地獄－社無完 "
        "ａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚ"
        "ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺ"
        "０１２３４５６７８９！？＃＆＊§☆◆∞∴♂♀…“”／．・SP←→終";
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        const HIGH_SCORE_LIST *const list = &high_scores->lists[difficulty];
        for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
            strcat(code_points, list->entries[i].name);
            strcat(code_points, list->entries[i].route);
        }
    }
    return FontAssets_LoadGameText(font, code_points, allocator, &out->font);
}
