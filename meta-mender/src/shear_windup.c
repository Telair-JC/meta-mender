/* The LAS-22 Shear's wind-up (the Helldrivers Warbond mod): each of its three heat sinks' own values for the charge needed to fire,
 * gained a second and lost a second (WeaponHeatComponentData members 148, 152 and 156 of the heat sink's entity delta), through
 * HellForge's set_stat (SDK 9), which refuses a field that is not where it is said to be.
 * Only with the Helldrivers Warbond mod loaded in this session: without it nothing is touched. The changes are made once the game's entity
 * data is in, tried again each second for a while; HellForge keeps them for the session, and a gun takes them when it is next built.
 * HellForge's stats list has the Standard Heatsink only; the other two were read in game (build 25480438), told apart by their heat a
 * second (14.5 High Capacity, 50 Rapid). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "hellforge_mod.h"

#define WARBOND_MOD "giblett.helldrivers-warbond"
#define STANDARD "Standard Heatsink", 0xB889C472C393E06Bull, 182
#define HIGH_CAPACITY "High Capacity Heatsink", 0x7DCA2947CCDA8F56ull, 180
#define RAPID "Rapid Heatsink", 0xB4E981030087D094ull, 181
#define SHEAR_GIVE_UP_SECONDS 90.0f

static const HfApi* g_hf;
static HfMod* g_mod;
static int g_state; /* 0 waiting for the entity data, 1 trying, 2 done */
static float g_wait, g_waited;
static struct { const char* sink; uint64_t resource; int64_t settings; const char* member; uint32_t offset; float value; const char* name; int done; } g_rows[] = {
    {STANDARD, "266:148", 174172, 40.0f, "charge needed to fire", 0},
    {STANDARD, "266:152", 174176, 400.0f, "charge gained per second", 0},
    {STANDARD, "266:156", 174180, 800.0f, "charge lost per second", 0},
    {HIGH_CAPACITY, "266:148", 173476, 40.0f, "charge needed to fire", 0},
    {HIGH_CAPACITY, "266:152", 173480, 400.0f, "charge gained per second", 0},
    {HIGH_CAPACITY, "266:156", 173484, 400.0f, "charge lost per second", 0},
    {RAPID, "266:148", 173822, 40.0f, "charge needed to fire", 0},
    {RAPID, "266:152", 173826, 200.0f, "charge gained per second", 0},
    {RAPID, "266:156", 173830, 400.0f, "charge lost per second", 0},
};
#define ROWS (sizeof g_rows / sizeof g_rows[0])
#define LOG(...) g_hf->log(g_mod, __VA_ARGS__)

static int WarbondLoaded(void)
{
    for (uint32_t i = 0; i < 512; i++)
    {
        HfModInfo m;
        memset(&m, 0, sizeof m);
        m.size = sizeof m;
        if (!g_hf->mods(g_mod, i, &m)) return 0;
        if (m.id && strcmp(m.id, WARBOND_MOD) == 0) return m.loaded != 0;
    }
    return 0;
}

static void EntitiesReady(HfMod* mod, HfEvent event, void* user)
{
    (void)mod; (void)event; (void)user;
    if (g_state != 0) return;
    if (!WarbondLoaded()) { g_state = 2; LOG("LAS-22 Shear wind-up: the Helldrivers Warbond mod is not on: nothing changed"); return; }
    g_state = 1;
}

void ShearWindupTick(float dt)
{
    int left = 0;
    if (g_state != 1) return;
    g_waited += dt;
    if ((g_wait -= dt) > 0.0f) return;
    g_wait = 1.0f;
    for (size_t i = 0; i < ROWS; i++)
    {
        if (g_rows[i].done) continue;
        HfStat stat = {"EntityDelta", g_rows[i].member, g_rows[i].resource, g_rows[i].settings, g_rows[i].offset, HF_TYPE_F32};
        HfValue value = HF_F32(g_rows[i].value);
        HfLiveValue before;
        int read = g_hf->get_stat(g_mod, &stat, &before);
        if (g_hf->set_stat(g_mod, &stat, &value, 0))
        {
            g_rows[i].done = 1;
            if (read) LOG("LAS-22 Shear wind-up, %s: %s %g -> %g", g_rows[i].sink, g_rows[i].name, before.now.number, (double)g_rows[i].value);
            else LOG("LAS-22 Shear wind-up, %s: %s set to %g", g_rows[i].sink, g_rows[i].name, (double)g_rows[i].value);
        }
        else left++;
    }
    if (!left) { g_state = 2; return; }
    if (g_waited < SHEAR_GIVE_UP_SECONDS) return;
    for (size_t i = 0; i < ROWS; i++)
        if (!g_rows[i].done) LOG("LAS-22 Shear wind-up, %s: %s not changed: HellForge refused it for %.0f s (its line above says why)", g_rows[i].sink, g_rows[i].name, (double)g_waited);
    g_state = 2;
}

void ShearWindupInit(const HfApi* hf, HfMod* mod)
{
    g_hf = hf;
    g_mod = mod;
    if (hf->size < offsetof(HfApi, mods) + sizeof hf->mods || !hf->mods || !hf->set_stat || !hf->get_stat)
    { g_state = 2; LOG("LAS-22 Shear wind-up: this HellForge is too old for it: nothing changed"); return; }
    if (hf->on(mod, HF_EVENT_ENTITIES_READY, EntitiesReady, NULL) != 0) { g_state = 2; LOG("LAS-22 Shear wind-up: could not wait for the entity data: nothing changed"); }
}
