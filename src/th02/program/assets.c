#include "th02/program/private.h"

#include "core/vfs.h"

RESULT ProgramAssets_Load(VFS *const files)
{
    MUST(Demos_Load(files, p_Program->assets.demos));
    RESULT result = OpeningAssets_Load(
        files, &p_Program->display.font,
        Arena_Allocator(&p_Program->assets.arena), &p_Program->assets.opening);
    if (IS_OK(result)) {
        result = Sprites_LoadGameplay(
            files, Arena_Allocator(&p_Program->assets.arena),
            &p_Program->assets.gameplay);
    }
    if (IS_OK(result)) {
        for (uint8_t shot = 0; IS_OK(result) && shot < 3; shot++) {
            result = Sprites_LoadBomb(
                files, shot, Arena_Allocator(&p_Program->assets.arena),
                &p_Program->assets.bombs[shot]);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMarisa(
                files, Arena_Allocator(&p_Program->assets.arena),
                &p_Program->assets.gameplay.bosses.marisa);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMima(
                files, Arena_Allocator(&p_Program->assets.arena),
                &p_Program->assets.gameplay.bosses.mima);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadSigma(
                files, Arena_Allocator(&p_Program->assets.arena),
                &p_Program->assets.gameplay.bosses.sigma);
        }
        for (uint8_t stage = 0; IS_OK(result) && stage < 6; stage++) {
            p_Program->assets.stage_patterns[stage] =
                p_Program->assets.gameplay.patterns;
            result = Sprites_LoadStage(
                files, stage, Arena_Allocator(&p_Program->assets.arena),
                &p_Program->assets.stage_patterns[stage],
                &p_Program->assets.stages[stage]);
            if (IS_OK(result)) {
                result = Scripts_LoadDialogue(
                    files, stage, Arena_Allocator(&p_Program->assets.arena),
                    &p_Program->assets.gameplay.bosses.stages[stage]);
            }
        }
    }
    if (IS_OK(result)) {
        const DRAW_TEXT_FONT font = Fonts_Graphics(&p_Program->display.font);
        result = EndingAssets_Load(
            files, &font, Arena_Allocator(&p_Program->assets.arena),
            &p_Program->assets.ending);
    }
    if (IS_OK(result)) {
        result = Music_Load(
            files, Arena_Allocator(&p_Program->assets.arena),
            &p_Program->assets.music);
    }
    return result;
}
