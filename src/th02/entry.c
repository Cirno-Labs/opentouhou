#define SDL_MAIN_USE_CALLBACKS
#include "th02/program.h"

#include "core/host/sdl.h"

#include <SDL3/SDL_main.h>

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[])
{
    Host_Use(&g_SdlHost);
    const SDL_HOST_STATUS status = SdlHost_Init(&g_GameDesc, argc, argv);
    if (status == SDL_HOST_CONTINUE) {
        Program_EnableLiveClock();
    }
    return (SDL_AppResult)status;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event)
{
    return (SDL_AppResult)SdlHost_Event(event);
}

SDL_AppResult SDL_AppIterate(void *appstate)
{
    const SDL_AppResult result = (SDL_AppResult)SdlHost_Iterate();
    return Program_Failed() ? SDL_APP_FAILURE : result;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result)
{
    SdlHost_Quit();
}
