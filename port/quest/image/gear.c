/* What your hands do with Snake's gear: magazines out and in, weapons from the body, things from the pouch. The app decides that it happened;
 * the counts, the checks and the sounds are the game's own. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "mgstype.h"
#include "game/game.h"
#include "libdg/libdg.h"
#include "libgv/libgv.h"
#include "menu/menuman.h"
#include "sound/g_sound.h"
#include "chara/snake/sna_init.h"
#include "../vr_shared.h"
#undef printf
#include "include/linkvar.h"
#include "gear.h"
static struct { char known, out; short rounds; } guns[WP_Max];              /* a gun put away half empty comes back half empty */
static int live = -1, out, kept, by_hand;                                   /* live: the gun in his hand now, once the game has made it */
static int Endless(int w) { return w == WP_Famas && GM_GameLevel == GM_LEVEL_VERYEASY; }
static int Size(int w) { return w == WP_Socom ? 12 : 25; }
static void Se(int id) { GM_SeSet2(0, 63, id); }
static void Made(int w) {
    live = w; out = 0; if (!by_hand || !guns[w].known) return;
    int n = guns[w].rounds; if (!Endless(w) && n > GM_Weapons[w]) n = GM_Weapons[w];
    GM_Magazine = n; out = guns[w].out; }
void *__real_NewSOCOM(CONTROL *c, OBJECT *o, int unit, u_long *flags, int side); void *__real_NewFAMAS(CONTROL *c, OBJECT *o, int unit, u_long *flags, int side);
void *__wrap_NewSOCOM(CONTROL *c, OBJECT *o, int unit, u_long *flags, int side) { void *w = __real_NewSOCOM(c, o, unit, flags, side); if (w && c == GM_PlayerControl) Made(WP_Socom); return w; }
void *__wrap_NewFAMAS(CONTROL *c, OBJECT *o, int unit, u_long *flags, int side) { void *w = __real_NewFAMAS(c, o, unit, flags, side); if (w && c == GM_PlayerControl) Made(WP_Famas); return w; }
/* Binoculars and camera look where your head turns. The stronger they magnify, the finer they follow. */
typedef struct { GV_ACT actor; CONTROL *control; OBJECT *parent; OBJECT_NO_ROTS object; short a, b; MAP *map; GV_PAD *pad; int c; short d[4]; SVECTOR from, look; } Glass; typedef struct { GV_ACT actor; CONTROL *control; OBJECT *parent; OBJECT_NO_ROTS object; short a, b; GV_PAD *pad; SVECTOR from, look; } Camera;
static GV_ACT *glass; static SVECTOR *look; static const char *glass_file;
void *__real_NewScope(CONTROL *c, OBJECT *o, int n); void *__real_NewJpegcam(CONTROL *c, OBJECT *o, int n);
void *__wrap_NewScope(CONTROL *c, OBJECT *o, int n) { Glass *g = __real_NewScope(c, o, n); if (g) { glass = &g->actor; glass_file = g->actor.filename; look = &g->look; } return g; }
void *__wrap_NewJpegcam(CONTROL *c, OBJECT *o, int n) { Camera *g = __real_NewJpegcam(c, o, n); if (g) { glass = &g->actor; glass_file = g->actor.filename; look = &g->look; } return g; }
void GearTurn(const VrInput *in, int *yaw, int *pitch) {                    /* how far to turn this tick, in the game's angles; rests are carried over */
    static float left[2]; float k = GM_Camera.zoom > 320 ? 480.f / GM_Camera.zoom : 1; if (k > 1) k = 1; if (k < 0.12f) k = 0.12f; left[0] += in->steer_yaw * k; left[1] += in->steer_pitch * k; *yaw = (int)left[0]; *pitch = (int)left[1]; left[0] -= *yaw; left[1] -= *pitch; }
int GearEmpty(void) { return by_hand && live >= 0 && live == GM_Weapon && GM_Magazine == 0; }                 /* nothing in the chamber, and nobody reloads it for you */
extern int is_disable_item(int item), menu_weapon_isWeaponDisabled_8003DF30(int id); extern void MENU_ItemUse(Menu_Item_Unknown *);
static int MayChange(int other) { return !(GM_GameStatus & (STATE_TAKING_PHOTO | STATE_MENU_DISABLE | STATE_EQUIP_OFF | STATE_DEMO | STATE_PADDEMO | STATE_GAME_OVER)) && !(GM_PlayerStatus & (PLAYER_MENU_DISABLE | PLAYER_PAD_OFF | other)) && !GV_PauseLevel; }
static void Use(int id) {                                                    /* the same call the item window makes */
    static union { Menu_Item_Unknown m; char room[sizeof(Menu_Item_Unknown) + 2 * sizeof(PANEL)]; } u; memset(&u, 0, sizeof u);
    u.m.field_20_array[0].field_0_id = id; u.m.field_20_array[0].field_2_num = GM_Items[id]; MENU_ItemUse(&u.m); if (GM_Items[id] <= 0 && GM_Item == id) GM_Item = IT_None; }
void GearTick(const VrInput *in, int active) {
    int w = GM_Weapon; by_hand = active && in->by_hand; if (live >= 0 && w != live) live = -1, out = 0;
    { const char *n = GM_GetArea(0); if ((GM_GameStatus & STATE_GAME_OVER) || (n && (!strcmp(n, "title") || !strcmp(n, "select")))) for (int i = 0; i < WP_Max; i++) guns[i].known = 0; }
    if (live >= 0) { int size = Size(live), total = Endless(live) ? 999 : GM_Weapons[live];
        if (!by_hand) out = 0;
        else if (in->mag == MAG_OUT && !out) { int n = GM_Magazine; out = 1; GM_Magazine = n > 0; kept = n > 0 ? n - 1 : 0; Se(SE_READY_WEAPON); }      /* the round in the chamber stays */
        else if ((in->mag == MAG_IN_NEW || in->mag == MAG_IN_SAME) && out) { int had = GM_Magazine > 0, n = (in->mag == MAG_IN_SAME ? kept : size) + had; if (n > total) n = total; out = 0; GM_MagazineMax = size + had; GM_Magazine = n; Se(SE_RELOAD); }
        guns[live].known = 1; guns[live].out = out; guns[live].rounds = GM_Magazine; }
    if (glass && (GM_Item == IT_Scope || GM_Item == IT_Camera) && glass->filename == glass_file) { if (in->steer && !GV_PauseLevel) { int y, p; GearTurn(in, &y, &p); look->vy = (look->vy + y) & 4095; p += look->vx; look->vx = p < -900 ? -900 : p > 900 ? 900 : p; } if (in->set_item == -1 && in->enabled && !GV_PauseLevel) { GM_Item = IT_None; Se(SE_ITEM_EQUIP); return; } }
    else if (GM_Item != IT_Scope && GM_Item != IT_Camera) glass = NULL;
    if (!active) return;
    /* Hit, falling or getting up, the game takes no change for a moment. What you asked for then happens as soon as it can, within a second. */
    static int want[2] = {-2, -2}, till[2]; if (in->set_weapon != -2) want[0] = in->set_weapon, till[0] = 30; if (in->set_item != -2) want[1] = in->set_item, till[1] = 30;
    if (want[0] != -2 && MayChange(PLAYER_WEAPON_DISABLE)) { int v = want[0]; want[0] = -2; if (v < 0) v = WP_None; if (v != w && (v == WP_None || (v < WP_Max && GM_Weapons[v] >= 0 && !menu_weapon_isWeaponDisabled_8003DF30(v)))) { GM_Weapon = v; GM_WeaponChanged = 1; Se(SE_ITEM_EQUIP); } }
    if (want[1] != -2 && MayChange(PLAYER_ITEM_DISABLE)) { int v = want[1]; want[1] = -2; if (v < 0) v = IT_None; if (v != GM_Item && (v == IT_None || (v < IT_Max && GM_Items[v] > 0 && !is_disable_item(v)))) { GM_Item = v; Se(SE_ITEM_EQUIP); } }
    for (int i = 0; i < 2; i++) if (want[i] != -2 && --till[i] <= 0) want[i] = -2;
    if (in->use_item >= 0 && in->use_item < IT_Max && GM_Items[in->use_item] > 0 && MayChange(PLAYER_ITEM_DISABLE)) Use(in->use_item); }
void GearScene(VrScene *s) {
    for (int i = 0; i < WP_Max && i < 10; i++) s->weapons[i] = GM_Weapons[i] < 0 ? -1 : menu_weapon_isWeaponDisabled_8003DF30(i) ? -2 : GM_Weapons[i];
    for (int i = 0; i < IT_Max && i < 24; i++) s->items[i] = GM_Items[i] <= 0 ? 0 : is_disable_item(i) ? -2 : GM_Items[i];
    if (GM_CardFlag <= 0) s->items[IT_Card] = 0;
    s->flags |= (MayChange(PLAYER_WEAPON_DISABLE) ? VR_WEAPONS : 0) | (MayChange(PLAYER_ITEM_DISABLE) ? VR_ITEMS : 0);
    int on = live >= 0 && live == GM_Weapon; s->gun = !on ? -1 : live == WP_Socom ? VR_SEAT_SOCOM : Endless(live) ? VR_SEAT_MP5 : VR_SEAT_FAMAS;
    s->mag_size = on ? Size(live) : 0; s->mag_out = on && out; s->spare = !on ? 0 : Endless(live) ? 999 : GM_Weapons[live] - GM_Magazine; }
