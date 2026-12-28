/* This edition describes weapons and items in Japanese only. Short English lines of our own, with the VR controls in mind. */
#include <stdio.h>
#define NL "\x80|"
static const char *const item[] = {
    "CIGARETTES" NL "Bad for your health." NL "The smoke shows hidden beams.", "BINOCULARS" NL "Look far ahead.",
    "CARDBOARD BOX A" NL "Hide in it. The label says" NL "it goes to the heliport.", "CARDBOARD BOX B" NL "Hide in it. The label says it" NL "goes to the nuke building.", "CARDBOARD BOX C" NL "Hide in it. The label says" NL "it goes to the snowfield.",
    "NIGHT VISION GOGGLES" NL "Bright view of dark places.", "THERMAL GOGGLES" NL "Shows heat: people, mines" NL "and hidden things.", "GAS MASK" NL "Your air lasts longer in gas.", "BODY ARMOR" NL "You take half the damage.", "KETCHUP" NL "Looks a lot like blood.",
    "STEALTH CAMOUFLAGE" NL "Almost nobody can see you.", "BANDANA" NL "You never run out of ammo.", "CAMERA" NL "Takes pictures.", "RATION" NL "Gives you health. Keep it" NL "equipped and it saves you once.", "COLD MEDICINE" NL "Stops the sneezing.",
    "DIAZEPAM" NL "Steady hands for sniping.", "PAL KEY" NL "Its shape changes with" NL "the temperature.", "ID CARD  LEVEL %d" NL "Equip it to open doors" NL "up to this level.", "TIME BOMB" NL "Throw it away, fast!", "MINE DETECTOR" NL "Shows mines on the radar.",
    "OPTICAL DISC" NL "Important data.", "ROPE" NL "For climbing down.", "HANDKERCHIEF" NL "Dogs know this scent.", "SUPPRESSOR" NL "Makes the SOCOM silent.",
    "FROZEN RATION" NL "Frozen solid. Keep it" NL "equipped to warm it up.", "FROZEN KETCHUP" NL "Frozen solid. Keep it" NL "equipped to warm it up.", "MINE DETECTOR" NL "Does not work on the" NL "hard and extreme levels."};
static const char *const weapon[] = {
    "SOCOM PISTOL" NL "Rest a finger on the trigger" NL "to aim. Pull it to fire.", "FAMAS RIFLE" NL "Hold the trigger to" NL "keep firing.", "GRENADE" NL "Hold the trigger, swing" NL "your arm and let go.", "NIKITA LAUNCHER" NL "You steer the missile" NL "with the stick.",
    "STINGER LAUNCHER" NL "Its missiles lock on and" NL "follow their target.", "CLAYMORE MINE" NL "Hits whoever walks in front." NL "Crawl over one to take it.", "C4 EXPLOSIVE" NL "Trigger: put it down." NL "The A button sets it off.", "STUN GRENADE" NL "Knocks guards out" NL "for a while.",
    "CHAFF GRENADE" NL "Blinds cameras and other" NL "electronics for a while.", "PSG1 SNIPER RIFLE" NL "You lie down to use it.", "MP5 SD" NL "Silent. Hold the trigger" NL "to keep firing."};
const char *__real_MgsLanguageDescription(unsigned id, int card);
const char *__wrap_MgsLanguageDescription(unsigned id, int card) {
    static char text[120]; const char *own = __real_MgsLanguageDescription(id, card), *t = id < sizeof item / sizeof *item ? item[id] : id >= 100 && id - 100 < sizeof weapon / sizeof *weapon ? weapon[id - 100] : NULL;
    if (own || !t) return own;
    snprintf(text, sizeof text, t, card); return text; }
