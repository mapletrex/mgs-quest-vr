/* Entry point the app calls. Startup order follows Re:Integral's src/main.c (MIT, see THIRD_PARTY.md). */
#include <psyz.h>
#include "../host_api.h"
#include "mgs_mods.h"
#include "mgs_stages.h"
#include "mgs_disc.h"
#include "mgs_cadence.h"
#include "mgs_bonus_items.h"
#include "mgs_controller_ports.h"
#include "mgs_mantis_memory.h"
#include "mgs_checkpoint.h"
#include "mgs_video.h"
#include "mgs_texture_correction.h"
#include "mgs_game_options.h"
#include "mgs_input_movie.h"
#include "mgs_loading.h"
#include "mgs_language.h"
#include "mgs_invulnerability.h"
extern int mgs_main(void);
extern void VrStart(void);
extern int Psyz_AudioInit(void);
static void OnVSync(void) { if (!MgsInputMovieVSync() || !MgsCadenceVSync()) exit(1); }
#define NEED(step) do { if (!(step)) { fprintf(stderr, "startup failed: %s\n", #step); fflush(stderr); fflush(stdout); return 1; } } while (0)
int quest_main(const char *disc1, const char *disc2, const char *stage) {
    static MgsVideoOptions video = {.width = 320, .height = 240};
    setvbuf(stdout, 0, _IOLBF, 0);
    if (!stage || !*stage) stage = "title";
    if (disc2 && !*disc2) disc2 = 0;
    printf("[quest] starting, stage %s\n", stage);
    NEED(MgsLanguageConfigure(0, 0));
    VrStart();
    NEED(MgsVideoConfigure(&video));
    NEED(MgsTextureCorrectionConfigure(0, 0, 0));
    MgsBonusItemsConfigure(0); MgsInvulnerabilityConfigure(0); MgsGameOptionsConfigure(0); MgsMantisMemoryConfigure(0);
    NEED(MgsCheckpointConfigure(0));
    NEED(MgsNativeConfigureStart(stage, -1));
    NEED(MgsModsConfigure(0) == 0);
    NEED(MgsCadenceConfigure(0, 0));
    NEED(MgsDiscConfigure(disc1, disc2) == 0);
    NEED(Psyz_AudioInit() == 0);
    NEED(MgsInputMovieConfigure(0, 0, 0, 0));
    NEED(MgsLoadingConfigure(0));
    MgsControllerPortsInit();
    Psyz_SetVSyncCb(OnVSync);
    puts("[quest] entering game");
    return mgs_main();
}
