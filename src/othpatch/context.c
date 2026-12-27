#include "othpatch/context.h"

#include "othpatch/fetch.h"
#include "othpatch/game.h"

// Opens the patch manager for the games whose files to download: the games
// beside othpatch and the games that the patches folder has a folder for.
RESULT App_OpenPatches(APP_CONTEXT *const run)
{
    Game_FindBeside(&run->games, run->arena, run->exe_dir, run->out);
    Game_FindDownloaded(&run->games, run->arena, run->dir, run->out);
    run->manager = PatchManager_Open(
        run->dir, run->args->repo, run->games.items, run->games.count,
        Fetch_Run);
    return OK;
}
