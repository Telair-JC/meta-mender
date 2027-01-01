/* The GR-8 Recoilless Rifle's HEAT round (projectile 153) hits and goes off as it always did; a moment later a second blast
 * where it hit throws shrapnel forward in a narrow cone, to reach what is under a plate the round broke.
 *
 * That is the game's own way to go off twice: a round whose row has an explosion delay stays where it hit for that long after
 * its impact explosion, then goes off with its expiry explosion. The Eagle 500kg Bomb (0.8 s), the Cluster Bomb and the
 * S-11 Speargun (0.5 s) and the Orbital Railcannon (0.01 s) do it. The HEAT round has neither an expiry explosion nor a delay,
 * so this adds both and leaves its impact explosion alone.
 *
 * The second blast is a copy of the Quasar Cannon's, for its look and sound, without damage or reach of its own. The shrapnel
 * is a copy of the LAS-16 Sickle's bolt, for its look, every value below written over it. That look comes with the Sickle's
 * package, which is not in the game unless someone carries one, so it is loaded and held before the round is changed.
 *
 * Offsets for game build 25480438. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "hellforge_mod.h"
#include "hellforge_functions.h"

/* ---- the values ---------------------------------------------------------------------------------------------------- */
#define PIECE_VELOCITY 2000.0f
#define PIECE_MASS 100.0f
#define PIECE_DRAG 1.0f    /* at 10 the air takes 40 % of their damage before the first hit, more the lower the frame rate */
#define PIECE_GRAVITY 1.0f
#define PIECE_PELLETS 1u  /* as all shrapnel the game's explosions throw: the piece count says how many there are */
#define PIECE_SLOWDOWN 0.8f /* at 0.5 they go through a whole Factory Strider and deal their damage to each part */
#define PIECE_CALIBER 20.0f
#define PIECE_RICOCHETS 1u
#define PIECE_RICOCHET_ANGLE 85.0f
#define PIECE_RICOCHET_SPEED 100.0f

#define PIECE_DAMAGE 250
#define PIECE_DURABLE 250
#define PIECE_DEMOLITION 20u
#define PIECE_STAGGER 20u
#define PIECE_PUSH 20u
static const uint32_t kPiecePenetration[4] = {8, 8, 7, 6}; /* direct, slight, large, extreme angle */

/* ---- what they are made from --------------------------------------------------------------------------------------- */
#define ROUND 153u                              /* the HEAT round */
#define SICKLE_BOLT 149u
#define SICKLE_DAMAGE 48u
#define QUASAR_IMPACT 67u                       /* the Quasar Cannon's explosion */
#define SICKLE_PACKAGE 0x6DB0C562C2BC10B3ull
#define SICKLE_EFFECT 0xFE7E1204782AB2D4ull
#define PARTICLES 0xA8193123526FAD64ull
#define ROW_SHRAPNEL 84u                        /* ExplosionSettings: the projectile its shrapnel is */
#define ROW_DELAY 0x98u                         /* ProjectileSettings: seconds from the impact explosion to the expiry one */
#define GIVE_UP_SECONDS 180.0f

/* ---- the settings, on the GR-8's page in the F8 menu --------------------------------------------------------------- */
enum { SET_ON, SET_PIECES, SET_CONE, SET_DELAY, SETTINGS };
typedef struct Settings { int on; uint32_t pieces; float cone, delay; } Settings;
static const Settings kDefaults = {1, 10u, 4.5f, 0.10f};
#define PIECES_MOST 50u
#define CONE_LEAST 0.1f                         /* 0 would throw it all around */
#define CONE_MOST 90.0f
#define DELAY_LEAST 0.01f                       /* the Railcannon's; at 0 the round is gone with its impact explosion */
#define DELAY_MOST 2.0f

enum { OFF, WAITING, LOADING, SETTING, ON, PAUSED };
static const HfApi* g_hf;
static HfMod* g_mod;
static int g_state = OFF;
static Settings g_set;
static uint32_t g_damage, g_piece, g_cone, g_impact;
static float g_wait, g_waited;
static uintptr_t g_delayAt;                     /* the HEAT round's explosion delay */
static uint32_t g_rewrites;
static char g_ini[1024];
#define LOG(...) g_hf->log(g_mod, __VA_ARGS__)

static int Here(uint64_t particles)
{
    HfFn_CanGetResource here = hf_fn_CanGetResource(g_mod);
    return here != NULL && here(PARTICLES, particles);
}

static void Off(const char* why)
{
    g_state = OFF;
    LOG("Recoilless: %s: the HEAT round stays the game's, without shrapnel", why);
}

/* ---- the new rows -------------------------------------------------------------------------------------------------- */
static int WriteRow(uintptr_t row, const void* bytes, size_t size)
{
    uint8_t now[512];
    if (size > sizeof now || g_hf->write(row + 4, (const uint8_t*)bytes + 4, size - 4) != 0) return 0;
    return g_hf->read(row, now, size) == 0 && memcmp(now, bytes, size) == 0;
}

static int FillDamage(void)
{
    uintptr_t row = g_hf->damage_row(g_damage);
    HfDamageInfo d;
    if (row == 0 || g_hf->read(row, &d, sizeof d) != 0 || d.id != g_damage) return 0;
    d.standard_damage = PIECE_DAMAGE;
    d.durable_damage = PIECE_DURABLE;
    memcpy(d.armor_penetration, kPiecePenetration, sizeof d.armor_penetration);
    d.demolition = PIECE_DEMOLITION;
    d.stagger = PIECE_STAGGER;
    d.push_force = PIECE_PUSH;
    d.status_1_type = d.status_2_type = d.status_3_type = d.status_4_type = 0;
    d.status_1_strength = d.status_2_strength = d.status_3_strength = d.status_4_strength = 0.0f;
    return WriteRow(row, &d, sizeof d);
}

static int FillPiece(void)
{
    uintptr_t row = g_hf->projectile_row(g_piece);
    HfProjectileSettings p;
    if (row == 0 || g_hf->read(row, &p, sizeof p) != 0 || p.type != g_piece || p.damage != g_damage) return 0;
    p.caliber = PIECE_CALIBER;
    p.pellet_count = PIECE_PELLETS;
    p.velocity = PIECE_VELOCITY;
    p.mass = PIECE_MASS;
    p.drag = PIECE_DRAG;
    p.gravity = PIECE_GRAVITY;
    p.lifetime = 0.0f; /* none: it flies until it hits, as most of the game's rounds do */
    p.lifetime_variance = 0.0f;
    p.penetration_slowdown = PIECE_SLOWDOWN;
    p.impact_explosion = 0;
    p.expiry_explosion = 0;
    p.arming_distance = 0.0f;
    p.ricochets = PIECE_RICOCHETS;
    p.ricochet_angle = PIECE_RICOCHET_ANGLE;
    p.ricochet_min_speed = PIECE_RICOCHET_SPEED;
    return WriteRow(row, &p, sizeof p);
}

static int FillCone(void)
{
    uintptr_t row = g_hf->explosion_row(g_cone);
    HfExplosionSettings e;
    uint32_t type = 0;
    if (row == 0 || g_hf->read(row, &e, sizeof e) != 0 || g_hf->read(row, &type, sizeof type) != 0 || type != g_cone) return 0;
    e.damage = 0; /* as the game's explosions that only throw something */
    e.inner_radius = e.outer_radius = e.shockwave_radius = 0.0f;
    e.cone_angle = g_set.cone;
    e.shrapnel_count = g_set.pieces;
    memcpy((uint8_t*)&e + ROW_SHRAPNEL, &g_piece, sizeof g_piece);
    return WriteRow(row, &e, sizeof e);
}

/* ---- the round's explosion delay, which HellForge has no name for yet ---------------------------------------------- */
static uintptr_t RoundRow(uint32_t type)
{
    HfFn_ProjectileInfoOf of = hf_fn_ProjectileInfoOf(g_mod);
    uintptr_t row = of != NULL ? (uintptr_t)of(type) : 0;
    uint32_t is = 0;
    return row != 0 && g_hf->read(row, &is, sizeof is) == 0 && is == type ? row : 0;
}

static float DelayOf(uint32_t type)
{
    uintptr_t row = RoundRow(type);
    float delay;
    return row != 0 && g_hf->read(row + ROW_DELAY, &delay, sizeof delay) == 0 && isfinite(delay) ? delay : -1.0f;
}

/* The field is where it should be when the rounds that are known to have a delay have one there. */
static int DelayKnown(void)
{
    static const struct { uint32_t type; float delay; } rounds[] = {{239u, 0.8f}, {277u, 0.01f}, {125u, 0.5f}, {286u, 0.5f}};
    int right = 0;
    for (size_t i = 0; i < sizeof rounds / sizeof rounds[0]; i++) right += fabsf(DelayOf(rounds[i].type) - rounds[i].delay) < 0.001f;
    LOG("Recoilless: the game's own explosion delays: 500kg Bomb %.2f s, Railcannon %.2f s, Speargun %.2f s, Cluster Bomb %.2f s; HEAT round %.2f s",
        (double)DelayOf(239u), (double)DelayOf(277u), (double)DelayOf(125u), (double)DelayOf(286u), (double)DelayOf(ROUND));
    return right >= 2;
}

static int SetDelay(float seconds)
{
    float now = -1.0f;
    return g_delayAt != 0 && g_hf->write(g_delayAt, &seconds, sizeof seconds) == 0 && g_hf->read(g_delayAt, &now, sizeof now) == 0 && now == seconds;
}

static int Payload(int expiry, uint32_t* type)
{
    HfField impact = HF_FIELD(ProjectileSettings, impact_explosion), end = HF_FIELD(ProjectileSettings, expiry_explosion);
    HfLiveValue now;
    if (!g_hf->get_live(g_mod, ROUND, expiry ? &end : &impact, &now)) return 0;
    *type = (uint32_t)now.now.number;
    return 1;
}

static void TakeBack(void)
{
    HfField end = HF_FIELD(ProjectileSettings, expiry_explosion);
    SetDelay(0.0f);
    g_hf->set_live(g_mod, ROUND, &end, NULL, 0);
}

static void RowsReady(HfMod* mod, HfEvent event, void* user)
{
    (void)mod; (void)event; (void)user;
    if (g_state != WAITING) return;
    if (!FillDamage()) { Off("the shrapnel's damage could not be set"); return; }
    if (!FillPiece()) { Off("the shrapnel's projectile could not be set"); return; }
    if (!FillCone()) { Off("the second blast could not be set"); return; }
    LOG("Recoilless: second blast %u: %u pieces of projectile %u within %.1f degrees; each %.0f m/s, %.0f g, %d / %d damage, penetration %u/%u/%u/%u",
        g_cone, g_set.pieces, g_piece, (double)g_set.cone, (double)PIECE_VELOCITY, (double)PIECE_MASS, PIECE_DAMAGE, PIECE_DURABLE,
        kPiecePenetration[0], kPiecePenetration[1], kPiecePenetration[2], kPiecePenetration[3]);
    g_waited = g_wait = 0.0f;
    g_state = g_set.on ? LOADING : PAUSED;
    if (!g_set.on) LOG("Recoilless: switched off in its settings");
}

/* ---- the round onto the second blast ------------------------------------------------------------------------------- */
static void Load(float dt)
{
    g_waited += dt;
    if ((g_wait -= dt) > 0.0f) return;
    g_wait = 1.0f;
    int sickle = g_hf->load_package(g_mod, SICKLE_PACKAGE);
    if (sickle == 0) { Off("the Sickle's package, which holds the shrapnel's look, did not load"); return; }
    if (sickle != HF_PACKAGE_RESIDENT || !Here(SICKLE_EFFECT))
    {
        if (g_waited > GIVE_UP_SECONDS) Off("the shrapnel's look was not loaded in time");
        return;
    }
    uint32_t expiry = 0;
    uintptr_t row = RoundRow(ROUND);
    if (row == 0 || !Payload(0, &g_impact) || !Payload(1, &expiry))
    {
        if (g_waited > GIVE_UP_SECONDS) Off("its HEAT round could not be read");
        return;
    }
    if (!DelayKnown()) { Off("the explosion delay is not where this game build has it"); return; }
    if (expiry != 0 && expiry != g_cone)
    {
        LOG("Recoilless: the HEAT round's expiry payload is %u already", expiry);
        Off("someone chose another payload for it (F8 or another mod), which stays");
        return;
    }
    float delay = DelayOf(ROUND);
    if (delay != 0.0f && g_delayAt == 0) { Off("another mod gave the HEAT round an explosion delay, which stays"); return; }
    HfField end = HF_FIELD(ProjectileSettings, expiry_explosion);
    HfValue value = HF_U32(g_cone);
    if (!g_hf->set_live(g_mod, ROUND, &end, &value, 0) && !g_hf->set_live(g_mod, ROUND, &end, &value, HF_LIVE_SHARED))
    { Off("HellForge refused the second blast (its line above says why)"); return; }
    g_delayAt = row + ROW_DELAY;
    g_state = SETTING;
    g_waited = g_wait = 0.0f;
}

/* HellForge holds the change back while it loads the blast's own package: it counts once the round reads back with it. */
static void Confirm(float dt)
{
    g_waited += dt;
    if ((g_wait -= dt) > 0.0f) return;
    g_wait = 1.0f;
    uint32_t expiry = 0;
    if (!Payload(1, &expiry) || expiry != g_cone)
    {
        if (g_waited < GIVE_UP_SECONDS) return;
        TakeBack();
        Off("the round did not take the second blast in time");
        return;
    }
    if (!SetDelay(g_set.delay)) { TakeBack(); Off("the explosion delay could not be set"); return; }
    g_state = ON;
    LOG("Recoilless: ready. The HEAT round still goes off with %u where it hits; %.2f s later with %u, which throws the shrapnel", g_impact,
        (double)g_set.delay, g_cone);
}

/* The game can load its projectile list again, and the F8 menu or another mod can change the round's payloads. */
static void Watch(float dt)
{
    if ((g_wait -= dt) > 0.0f) return;
    g_wait = 1.0f;
    uint32_t impact = g_impact, expiry = g_cone;
    uintptr_t row = RoundRow(ROUND);
    if (row == 0 || !Payload(0, &impact) || !Payload(1, &expiry)) return;
    g_delayAt = row + ROW_DELAY;
    if (impact != g_impact) { LOG("Recoilless: the HEAT round's impact payload is %u now (was %u)", impact, g_impact); g_impact = impact; }
    float delay = DelayOf(ROUND), want = expiry != 0 ? g_set.delay : 0.0f; /* a payload tried in the F8 menu comes as late */
    if (delay == want) return;
    SetDelay(want);
    if (g_rewrites++ < 5) LOG("Recoilless: the HEAT round's explosion delay was %.2f s, set to %.2f s (its expiry payload is %u)", (double)delay, (double)want, expiry);
}

/* ---- the settings file, mods\meta-mender-recoilless.ini ------------------------------------------------------------ */
/* mod_folder is mods\<mod> or mods\.unpacked\<zip>\<mod>. */
static void FindIni(void)
{
    const char* folder = g_hf->mod_folder(g_mod);
    size_t n = folder != NULL ? strlen(folder) : 0;
    g_ini[0] = 0;
    if (n == 0 || n > sizeof g_ini - 40) return;
    memcpy(g_ini, folder, n + 1);
    for (char* c = g_ini; *c; c++) if (*c == '/') *c = '\\';
    while (n > 0 && g_ini[n - 1] == '\\') g_ini[--n] = 0;
    char* cut = strstr(g_ini, "\\.unpacked\\");
    if (cut == NULL) cut = strrchr(g_ini, '\\');
    if (cut == NULL) { g_ini[0] = 0; return; }
    strcpy(cut, "\\meta-mender-recoilless.ini");
}

static FILE* OpenIni(const wchar_t* mode)
{
    wchar_t path[1024];
    if (g_ini[0] == 0 || MultiByteToWideChar(CP_UTF8, 0, g_ini, -1, path, 1024) == 0) return NULL;
    return _wfopen(path, mode);
}

static int Fits(const Settings* s)
{
    return (s->on == 0 || s->on == 1) && s->pieces >= 1 && s->pieces <= PIECES_MOST && s->cone >= CONE_LEAST && s->cone <= CONE_MOST &&
        s->delay >= DELAY_LEAST && s->delay <= DELAY_MOST;
}

static void ReadIni(void)
{
    FILE* f = OpenIni(L"rb");
    if (f == NULL) return;
    char line[256], key[32];
    double value;
    while (fgets(line, sizeof line, f) != NULL)
    {
        Settings s = g_set;
        if (sscanf(line, " %31[a-z_] = %lf", key, &value) != 2 || !isfinite(value) || fabs(value) > 1000.0) continue;
        if (!strcmp(key, "shrapnel")) s.on = (int)value;
        else if (!strcmp(key, "pieces")) s.pieces = value >= 1.0 ? (uint32_t)value : 0;
        else if (!strcmp(key, "cone")) s.cone = (float)value;
        else if (!strcmp(key, "delay")) s.delay = (float)value;
        else continue;
        if (Fits(&s)) g_set = s;
        else LOG("Recoilless: %s = %g in meta-mender-recoilless.ini is out of range: not used", key, value);
    }
    fclose(f);
    LOG("Recoilless: settings from meta-mender-recoilless.ini: shrapnel %s, %u pieces, %.2f degrees, %.3f s", g_set.on ? "on" : "off", g_set.pieces,
        (double)g_set.cone, (double)g_set.delay);
}

#ifdef HF_PROVIDER_TARGET_EDITOR_PAGE /* HellForge builds from before mod settings in the F8 menu read the file only */
static int WriteIni(const Settings* s)
{
    FILE* f = OpenIni(L"wb");
    if (f == NULL) return 0;
    int good = fprintf(f, "; Meta Mender: the GR-8 Recoilless Rifle's shrapnel, as set on its page in the F8 menu. Read when the game starts.\r\n"
        "; Everyone in a co-op lobby needs the same values.\r\n"
        "shrapnel = %d\r\npieces = %u\r\ncone = %.3f\r\ndelay = %.3f\r\n", s->on, s->pieces, (double)s->cone, (double)s->delay) > 0;
    return fclose(f) == 0 && good;
}

/* ---- the F8 menu --------------------------------------------------------------------------------------------------- */
static HfProviderValue Number(uint32_t type, double value)
{
    HfProviderValue v;
    memset(&v, 0, sizeof v);
    v.type = type;
    v.flags = HF_PROVIDER_PRESENT;
    if (type == HF_PROVIDER_F64) v.data.f64 = value;
    else v.data.u64 = (uint64_t)value;
    return v;
}

/* As the menu shows it: 4.5, not 4.5000000000000001 or 0.10000000149011612. */
static double Plain(float value) { return round((double)value * 1000.0) / 1000.0; }

static HfProviderField Field(const char* key, const char* title, const char* unit, uint32_t type, double least, double most, double step,
    double usual, double now)
{
    HfProviderField f;
    memset(&f, 0, sizeof f);
    f.size = sizeof f;
    f.type = type;
    f.flags = HF_PROVIDER_EDITABLE;
    snprintf(f.key, sizeof f.key, "%s", key);
    snprintf(f.title, sizeof f.title, "%s", title);
    snprintf(f.unit, sizeof f.unit, "%s", unit);
    if (type != HF_PROVIDER_BOOL)
    {
        f.flags |= HF_PROVIDER_BOUNDED;
        f.minimum = Number(type, least);
        f.maximum = Number(type, most);
        f.step = Number(type, step);
    }
    f.default_value = Number(type, usual);
    f.configured = f.effective = Number(type, now);
    return f;
}

static int Apply(HfMod* mod, const HfProviderBatch* batch, HfProviderResult* result, void* user)
{
    (void)mod; (void)user;
    Settings s = g_set;
    for (uint32_t i = 0; i < batch->count; i++)
    {
        const HfProviderEdit* e = &batch->edits[i];
        if (!strcmp(e->key, "shrapnel")) s.on = e->value.data.u64 != 0;
        else if (!strcmp(e->key, "pieces")) s.pieces = e->value.data.u64 <= PIECES_MOST ? (uint32_t)e->value.data.u64 : 0;
        else if (!strcmp(e->key, "cone")) s.cone = (float)e->value.data.f64;
        else if (!strcmp(e->key, "delay")) s.delay = (float)e->value.data.f64;
    }
    if (!Fits(&s)) { snprintf(result->reason, sizeof result->reason, "out of range"); return 0; }
    Settings before = g_set;
    g_set = s;
    if (g_state >= LOADING && !FillCone())
    {
        g_set = before;
        snprintf(result->reason, sizeof result->reason, "the second blast could not be changed");
        return 0;
    }
    if (g_state == ON && s.on) g_wait = 0.0f; /* the next update's Watch writes the delay */
    else if (g_state == PAUSED && s.on) { g_state = LOADING; g_waited = g_wait = 0.0f; }
    else if (g_state >= LOADING && !s.on) { TakeBack(); g_state = PAUSED; }
    int saved = WriteIni(&g_set);
    result->effect = HF_PROVIDER_EFFECT_NEXT_USE;
    result->persistence = saved ? HF_PROVIDER_PERSIST_SAVED : HF_PROVIDER_PERSIST_FAILED;
    if (g_state == OFF) snprintf(result->reason, sizeof result->reason, "the shrapnel is off this session (Meta Mender's log says why)");
    LOG("Recoilless: set in the F8 menu: shrapnel %s, %u pieces, %.2f degrees, %.3f s%s", s.on ? "on" : "off", s.pieces, (double)s.cone, (double)s.delay,
        saved ? "" : " (not saved: the settings file could not be written)");
    return 1;
}

static void Menu(void)
{
    HMODULE loader = GetModuleHandleW(L"hellforge_modloader.dll");
    HfProviderApiExport attest = NULL;
    FARPROC found = loader != NULL ? GetProcAddress(loader, HF_PROVIDER_API_EXPORT) : NULL;
    memcpy(&attest, &found, sizeof attest);
    if (attest == NULL || attest() != g_hf || g_hf->size < offsetof(HfApi, provider_register) + sizeof g_hf->provider_register || g_hf->provider_register == NULL)
    {
        LOG("Recoilless: this HellForge takes no settings from mods: they are in mods\\meta-mender-recoilless.ini only");
        return;
    }
    HfProviderField fields[SETTINGS];
    fields[SET_ON] = Field("shrapnel", "Shrapnel after the hit", "", HF_PROVIDER_BOOL, 0, 1, 1, kDefaults.on, g_set.on);
    fields[SET_PIECES] = Field("pieces", "Pieces", "", HF_PROVIDER_U64, 1, PIECES_MOST, 1, kDefaults.pieces, g_set.pieces);
    fields[SET_CONE] = Field("cone", "Cone angle", "degrees", HF_PROVIDER_F64, Plain(CONE_LEAST), CONE_MOST, 0.5, Plain(kDefaults.cone), Plain(g_set.cone));
    fields[SET_DELAY] = Field("delay", "Delay after the hit", "seconds", HF_PROVIDER_F64, Plain(DELAY_LEAST), DELAY_MOST, 0.01, Plain(kDefaults.delay), Plain(g_set.delay));
    HfProviderDef def;
    memset(&def, 0, sizeof def);
    def.size = sizeof def;
    def.field_count = SETTINGS;
    def.fields = fields;
    def.apply = Apply;
    snprintf(def.key, sizeof def.key, "recoilless_shrapnel");
    snprintf(def.title, sizeof def.title, "HEAT shrapnel (Meta Mender)");
    def.target_kind = HF_PROVIDER_TARGET_EDITOR_PAGE;
    snprintf(def.target_category, sizeof def.target_category, "support");
    snprintf(def.target_page, sizeof def.target_page, "stratagems/GR-8 Recoilless Rifle");
    if (g_hf->provider_register(g_mod, &def) != 0) { LOG("Recoilless: its settings are on the GR-8 Recoilless Rifle's page in the F8 menu"); return; }
    def.target_kind = 0;
    def.target_category[0] = def.target_page[0] = 0;
    if (g_hf->provider_register(g_mod, &def) != 0) LOG("Recoilless: its settings are in the F8 menu, without a page of their own");
    else LOG("Recoilless: the F8 menu did not take its settings: they are in mods\\meta-mender-recoilless.ini only");
}
#else
static void Menu(void) { LOG("Recoilless: this HellForge takes no settings from mods: they are in mods\\meta-mender-recoilless.ini only"); }
#endif

/* ---- start and every update ---------------------------------------------------------------------------------------- */
void RecoillessTick(float dt)
{
    if (g_state == LOADING) Load(dt);
    else if (g_state == SETTING) Confirm(dt);
    else if (g_state == ON) Watch(dt);
}

/* Called from hellforge_mod_init: HellForge takes new rows and settings only then. */
void RecoillessInit(const HfApi* hf, HfMod* mod)
{
    g_hf = hf;
    g_mod = mod;
    g_set = kDefaults;
    if (hf->size < offsetof(HfApi, explosion_row) + sizeof hf->explosion_row || !hf->add_explosion || !hf->explosion_row)
    { Off("this HellForge is too old for it"); return; }
    HfDamage damage = {.size = sizeof damage, .base = SICKLE_DAMAGE, .name = "recoilless_shrapnel_damage"};
    if ((g_damage = hf->add_damage(mod, &damage)) == 0) { Off("its shrapnel's damage was not added"); return; }
    HfProjectile piece = {.size = sizeof piece, .base = SICKLE_BOLT, .name = "recoilless_shrapnel", .damage = g_damage};
#ifdef HF_PROVIDER_TARGET_EDITOR_PAGE
    piece.title = "Recoilless Shrapnel"; /* its name in the F8 menu */
#endif
    if ((g_piece = hf->add_projectile(mod, &piece)) == 0) { Off("its shrapnel was not added"); return; }
    HfExplosion cone = {.size = sizeof cone, .base = QUASAR_IMPACT, .name = "recoilless_second_blast"};
    if ((g_cone = hf->add_explosion(mod, &cone)) == 0) { Off("its second blast was not added"); return; }
    if (hf->on(mod, HF_EVENT_PROJECTILES_READY, RowsReady, NULL) != 0) { Off("could not wait for the explosion list"); return; }
    g_state = WAITING;
    FindIni();
    ReadIni();
    Menu();
}
