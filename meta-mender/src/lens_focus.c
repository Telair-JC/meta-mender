/* Focus Lens spread (Meta Mender): the LAS-12 Sai's Focus Lens (laser_blaster_focus) sets the Sai's horizontal and vertical spread
 * to 75; this makes it 15, so the lens is a real gain on the Sai's own spread (Meta Mender gives the Sai 30).
 *
 * It is two set_stat calls (HellForge's SDK 9): the lens's entity delta, WeaponDataComponentData's members 84 and 88 (the spread words,
 * which sit just before the ergonomics modifier HellForge's catalogue names; see lens_focus.h). HellForge writes them once, into the
 * game's own delta table, where it writes an attachment's stats file values at boot; its own copy of the table that weapons are built
 * from follows the game's. Nothing is polled or written again: the mod tries once the game's entity data is ready, again every two
 * seconds while HellForge says its table is not loaded yet (30 tries at most), and again only if the game reloads that data
 * (HF_EVENT_ENTITIES_READY). HellForge's get_stat cannot read these two fields (its snapshot holds only the lens's ergonomics), so they
 * are not read first: set_stat is called directly, and HellForge logs the value each change replaced. It refuses a field that is not a
 * 4-byte delta of that component, member and offset in the lens's record, writes nothing then, and this mod's log carries its reason.
 *
 * A weapon takes an attachment's values when it is built, so a Sai that is already built keeps what it had: take the Sai out of the
 * loadout and put it back (or start a mission) to see the new spread. Every step is in the mod's log ("Focus Lens spread: ..."). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hellforge_mod.h"
#include "lens_focus.h"

static const HfApi* g_hf;
static HfMod* g_mod;
static LfState g_lf;
static int g_usable;
static volatile int g_rearm;

#define LOG(...) g_hf->log(g_mod, __VA_ARGS__)

static int Set(void* ctx, int field, float value, char* why, size_t whySize)
{
    HfStat st = {"EntityDelta", kLfFields[field].component, LF_HASH, LF_RECORD, kLfFields[field].offset, HF_TYPE_F32};
    HfValue v = HF_F32(value);
    (void)ctx;
    if (g_hf->set_stat(g_mod, &st, &v, 0) != 0) return 1;
    /* refused: HellForge's own line for it is the mod's last log line, until this mod logs something else */
    why[0] = 0;
    if (g_hf->size >= offsetof(HfApi, last_log) + sizeof g_hf->last_log && g_hf->last_log)
    {
        const char* last = g_hf->last_log(g_mod);
        if (last) snprintf(why, whySize, "%s", last);
    }
    return strstr(why, "not loaded yet") != NULL ? -1 : 0;
}

static void Say(void* ctx, const char* text)
{
    (void)ctx;
    LOG("%s", text);
}

/* the entity data is ready (and again if the game reloads it): the next game-thread tick looks */
static void EntitiesReady(HfMod* mod, HfEvent event, void* user)
{
    (void)mod; (void)event; (void)user;
    g_rearm = 1;
}

void LensFocusInit(const HfApi* hf, HfMod* mod)
{
    g_hf = hf; g_mod = mod;
    if (hf->size < offsetof(HfApi, set_stat) + sizeof hf->set_stat || !hf->set_stat)
    { LOG("Focus Lens spread: this HellForge has no set_stat (SDK 9), so the lens's spread stays 75"); return; }
    if (hf->on(mod, HF_EVENT_ENTITIES_READY, EntitiesReady, NULL) != 0)
    { LOG("Focus Lens spread: HellForge would not give the entity-data event, so the lens's spread stays 75"); return; }
    g_usable = 1;
}

/* From Meta Mender's game-thread tick */
void LensFocusTick(float dt)
{
    if (!g_usable) return;
    if (g_rearm) { g_rearm = 0; lf_arm(&g_lf); }
    lf_tick(&g_lf, dt, Set, Say, NULL);
}
