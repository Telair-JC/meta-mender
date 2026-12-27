/* Mod content values: the changes to weapons and stratagems other mods add (Beelzebub's Strat Pack, Scope of Authority),
 * from mod-content-stats.json in this mod's folder, applied in game the way HellForge 0.3.0-beta's F8 editor applies
 * its own mod-stats.json (native/editor/app.cpp AddStratagemPage / ApplyModValues, catalog.cpp AddCopy):
 *
 *   "mod:<stratagem identity>": a mod stratagem. Its page is a copy of the page of the stratagem it is like
 *     (HfContent.editor_like), each field pointed at the stratagem's own records: its settings row, the entities it
 *     shows (editor_entities), the projectiles and damage those entities fire where they differ from the page's, and the
 *     projectiles and damage its mod copied once from the page's. A field of an entity record is kept only where the
 *     stratagem's entity has one HellForge can read.
 *   "mod:giblett.scope-of-authority": Scope of Authority's R-40 Sightliner and P-44 Mist pages, which that mod adds to
 *     F8 itself: the weapons' own records, and the round and damage each weapon fires.
 *
 * The pages are in mod_pages.h (generated from F8's catalogue and Scope of Authority's pages). Each value is a live edit
 * (set_live): HellForge keeps it for the session and renews it when the game reloads its data. F8's own saved values for
 * the same fields, if any, sit above these (an editor's live edit outranks a code mod's). Nothing is written to any
 * file. Every value that cannot be applied is named in this mod's log with the reason. Every value written to another mod's
 * content is then read back every 3 s for 30 s and put back if that mod changed it (VERIFY, below). */

/* Which parts of this file the mod built from it uses. Meta Mender uses all of it. Gunplay Governor carries a copy of this file with
 * all three switches at 0: it applies the stat rows only. */
#ifndef MOD_CONTENT_TEXT_SWEEP
#define MOD_CONTENT_TEXT_SWEEP 1 /* the AR-23L Liberator Legacy's description text (its burst fire mode) */
#endif
#ifndef MOD_CONTENT_COPIES
#define MOD_CONTENT_COPIES 1 /* the G-23 Stun -> G-109 Urchin status copy */
#endif
#ifndef MOD_CONTENT_FALCHION_HEAT
#define MOD_CONTENT_FALCHION_HEAT 1 /* the LAS-23 Falchion's heat per shot (the Laser Bushwhacker's own heat per shot variable) */
#endif
#ifndef MOD_CONTENT_VERIFY
#define MOD_CONTENT_VERIFY 1 /* the values written to other mods' content are read back every 3 s for 30 s and put back if changed */
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hellforge_mod.h"
#include "cJSON.h"
#include "mod_pages.h"

#define VALUES_FILE "mod-content-stats.json"
#define LAYOUT 25480438u
#define RETRY_SECONDS 1.0f
#define GIVE_UP_SECONDS 90.0f
#define MAX_MAP 64
#define MAX_CONTENT 4096

static const HfApi* g_hf;
static HfMod* g_mod;
static int g_state;              /* 0 waiting for the game's data, 1 trying, 2 done */
static int g_entitiesReady, g_projectilesReady;
static float g_wait, g_waited;
static cJSON* g_values;

#define LOG(...) g_hf->log(g_mod, __VA_ARGS__)

/* what is written to another mod's content is watched afterwards (VERIFY, below the description text) */
static void Guard(HfRef target, const HfField* field, const HfValue* value, uint32_t flags, const char* what);
static int RewriteLineOk(void);
static void VerifyArm(const char* why);
static void VerifyTick(float dt);

/* ---- reading the values file ------------------------------------------------------------------------------------ */

static cJSON* ReadValues(void)
{
    const char* folder = g_hf->mod_folder(g_mod);
    char path[MAX_PATH * 3];
    snprintf(path, sizeof path, "%s\\%s", folder ? folder : ".", VALUES_FILE);
    wchar_t wide[MAX_PATH * 2];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH * 2)) return NULL;
    HANDLE f = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) { LOG("mod content: %s not found; no mod content values", VALUES_FILE); return NULL; }
    LARGE_INTEGER size;
    char* text = NULL;
    DWORD got = 0;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (16ll << 20) && (text = (char*)malloc((size_t)size.QuadPart + 1)))
    {
        if (!ReadFile(f, text, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart) { free(text); text = NULL; }
        else text[got] = 0;
    }
    CloseHandle(f);
    if (!text) { LOG("mod content: %s could not be read", VALUES_FILE); return NULL; }
    const char* body = text;
    if ((unsigned char)body[0] == 0xEF && (unsigned char)body[1] == 0xBB && (unsigned char)body[2] == 0xBF) body += 3;
    cJSON* root = cJSON_Parse(body);
    if (!root || !cJSON_IsObject(root))
    {
        const char* at = cJSON_GetErrorPtr();
        LOG("mod content: %s is not valid JSON (near: %.40s); no mod content values", VALUES_FILE, at ? at : "?");
        cJSON_Delete(root);
        root = NULL;
    }
    free(text);
    return root;
}

/* ---- live reads ------------------------------------------------------------------------------------------------- */

static int ReadU32(const char* component, uint64_t target, uint16_t offset, uint64_t* out)
{
    HfField field = {component, LAYOUT, offset, 4, HF_TYPE_U32, 0};
    HfLiveValue value;
    if (!g_hf->get_live(g_mod, target, &field, &value)) return 0;
    *out = (uint64_t)value.now.number;
    return 1;
}

static int Readable(const PageRow* r, uint64_t ref)
{
    HfField field = {r->component, LAYOUT, r->offset, (uint16_t)(r->type == HF_TYPE_U8 ? 1 : 4), r->type, 0};
    HfLiveValue value;
    return g_hf->get_live(g_mod, ref, &field, &value) != 0;
}

/* ---- F8's remap: where each field of the page points for a mod stratagem ---------------------------------------- */

typedef struct { uint64_t from, to; } Pair;
typedef struct { Pair stratagem[MAX_MAP], entity[MAX_MAP], projectile[MAX_MAP], damage[MAX_MAP]; int ns, ne, np, nd; } Remap;

static int Find(const Pair* m, int n, uint64_t from, uint64_t* to)
{
    for (int i = 0; i < n; i++) if (m[i].from == from) { *to = m[i].to; return 1; }
    return 0;
}

static void Put(Pair* m, int* n, uint64_t from, uint64_t to, int replace)
{
    for (int i = 0; i < *n; i++) if (m[i].from == from) { if (replace) m[i].to = to; return; }
    if (*n < MAX_MAP) m[(*n)++] = (Pair){from, to};
}

static HfContent g_content[MAX_CONTENT];
static int g_contentCount;

static void ReadContent(void)
{
    g_contentCount = 0;
    if (g_hf->size < offsetof(HfApi, content) + sizeof(void*) || !g_hf->content) return;
    for (uint32_t i = 0; i < MAX_CONTENT; i++)
    {
        HfContent c;
        memset(&c, 0, sizeof c);
        c.size = sizeof c;
        if (!g_hf->content(g_mod, i, &c)) break;
        g_content[g_contentCount++] = c;
    }
}

static int SameMod(const HfContent* a, const HfContent* b) { return a->mod && b->mod && !strcmp(a->mod, b->mod); }

static void BuildRemap(const HfContent* s, Remap* r)
{
    memset(r, 0, sizeof *r);
    Put(r->stratagem, &r->ns, s->editor_like, s->id, 1);
    for (const HfEditorEntity* e = s->editor_entities; e && e->entity; e++) Put(r->entity, &r->ne, e->like, e->entity, 1);
    /* what each entity standing in fires, against what the page's entity fires, and the damage of each */
    for (int i = 0; i < r->ne; i++)
    {
        uint64_t a, b;
        if (ReadU32("ProjectileWeaponComponentData", r->entity[i].from, 0, &a) && ReadU32("ProjectileWeaponComponentData", r->entity[i].to, 0, &b) &&
            a != b && b != 0) Put(r->projectile, &r->np, a, b, 1);
    }
    for (int i = 0; i < r->np; i++)
    {
        uint64_t da, db;
        if (ReadU32("ProjectileSettings", r->projectile[i].from, 0x3C, &da) && ReadU32("ProjectileSettings", r->projectile[i].to, 0x3C, &db) &&
            da != db && db != 0) Put(r->damage, &r->nd, da, db, 1);
    }
    /* else the projectiles and damage its mod copied from the page's, one copy of each base */
    for (int i = 0; i < g_contentCount; i++)
    {
        const HfContent* c = &g_content[i];
        if (!SameMod(c, s) || (c->kind != HF_KIND_PROJECTILE && c->kind != HF_KIND_DAMAGE)) continue;
        int copies = 0;
        for (int j = 0; j < g_contentCount; j++) if (SameMod(&g_content[j], s) && g_content[j].kind == c->kind && g_content[j].base == c->base) copies++;
        if (copies != 1) continue;
        if (c->kind == HF_KIND_PROJECTILE) Put(r->projectile, &r->np, c->base, c->id, 0);
        else Put(r->damage, &r->nd, c->base, c->id, 0);
    }
}

/* where a row of the page points in the copy; 0 when it has nothing to point at */
static int Pointed(const PageRow* row, const Remap* r, uint64_t* ref)
{
    if (!strcmp(row->component, "StratagemDefinition")) return Find(r->stratagem, r->ns, row->ref, ref);
    if (!strcmp(row->component, "ProjectileSettings")) return Find(r->projectile, r->np, row->ref, ref);
    if (!strcmp(row->component, "DamageInfo")) return Find(r->damage, r->nd, row->ref, ref);
    if (strstr(row->component, "ComponentData")) return Find(r->entity, r->ne, row->ref, ref);
    return 0;
}

/* ---- applying -------------------------------------------------------------------------------------------------- */

typedef struct { int applied, refused, missing, waiting; } Tally;

static int Write(const PageRow* row, uint64_t ref, double value, const char* where, const char* key)
{
    HfField field = {row->component, LAYOUT, row->offset, (uint16_t)(row->type == HF_TYPE_U8 ? 1 : 4), row->type, 0};
    HfValue v = {row->type, row->unlimited && value == -1 ? 4294967295.0 : value, 0};
    if (g_hf->set_live(g_mod, ref, &field, &v, row->shared ? HF_LIVE_SHARED : 0))
    {
        char what[200];
        snprintf(what, sizeof what, "%s %s", where, key);
        Guard(ref, &field, &v, row->shared ? HF_LIVE_SHARED : 0, what);
        return 1;
    }
    LOG("mod content: %s %s = %g refused (%s)", where, key, value, g_hf->last_log(g_mod));
    return 0;
}

/* A mod stratagem's values; *waiting when something it needs is not readable yet. */
static void ApplyStratagem(const char* name, const cJSON* values, int final, Tally* t)
{
    const HfContent* s = NULL;
    for (int i = 0; i < g_contentCount && !s; i++) if (g_content[i].kind == HF_KIND_STRATAGEM && g_content[i].name && !strcmp(g_content[i].name, name)) s = &g_content[i];
    int count = cJSON_GetArraySize(values);
    /* the content list is complete once every mod's init has run, so a stratagem missing now is not coming */
    if (!s) { if (final) { LOG("mod content: %s is not added by any mod this session; its %d value(s) skipped", name, count); t->missing += count; } return; }
    const Page* page = NULL;
    for (size_t i = 0; i < sizeof kPages / sizeof kPages[0] && !page; i++) if (!kPages[i].category && kPages[i].likeType == s->editor_like) page = &kPages[i];
    /* a stratagem whose page this mod has no table for (the Beelzebub tanks take the Bastion's and the Maelstrom's) still takes its
     * mission uses: the one field every stratagem's page has, StratagemDefinition +80, pointed at the stratagem itself */
    static PageRow usesRow;
    static Page usesPage;
    if (!page)
    {
        int others = 0;
        const cJSON* k;
        cJSON_ArrayForEach(k, values) if (strcmp(k->string, "stratagem.max_uses")) others++;
        if (others == 0)
        {
            usesRow = (PageRow){"stratagem.max_uses", "StratagemDefinition", s->editor_like, 0, 80, HF_TYPE_U32, 1, 1};
            usesPage = (Page){"mission uses only", s->editor_like, NULL, NULL, &usesRow, 1};
            page = &usesPage;
        }
    }
    if (!page)
    {
        if (final) { LOG("mod content: %s takes the page of stratagem type %llu, which this mod has no table for; its %d value(s) skipped", name,
            (unsigned long long)s->editor_like, count); t->missing += count; }
        return;
    }
    Remap remap;
    BuildRemap(s, &remap);
    const cJSON* v;
    cJSON_ArrayForEach(v, values)
    {
        if (!cJSON_IsNumber(v)) { if (final) { LOG("mod content: %s %s is not a number; skipped", name, v->string); t->missing++; } continue; }
        /* the page's last row of that key that points at something of the stratagem's own, as F8's copy keeps it */
        const PageRow* use = NULL;
        uint64_t ref = 0;
        int unreadable = 0;
        for (uint32_t i = 0; i < page->count; i++)
        {
            const PageRow* row = &page->rows[i];
            uint64_t to;
            if (strcmp(row->key, v->string) || !Pointed(row, &remap, &to)) continue;
            if (strstr(row->component, "ComponentData") && !Readable(row, to)) { unreadable = 1; continue; }
            use = row; ref = to;
        }
        if (!use)
        {
            if (!final && unreadable) { t->waiting++; continue; }
            if (final) { LOG("mod content: %s %s is not on its page (%s's), so F8 has no field for it either; skipped", name, v->string, page->name); t->missing++; }
            continue;
        }
        if (!strstr(use->component, "ComponentData") && !Readable(use, ref) && !final) { t->waiting++; continue; }
        if (!final) continue;
        if (Write(use, ref, v->valuedouble, name, v->string)) t->applied++; else t->refused++;
    }
}

/* Scope of Authority's R-40 Sightliner or P-44 Mist page. */
static void ApplyWeapon(const char* category, const char* target, const cJSON* values, int final, Tally* t)
{
    const Page* page = NULL;
    for (size_t i = 0; i < sizeof kPages / sizeof kPages[0] && !page; i++)
        if (kPages[i].category && !strcmp(kPages[i].category, category) && !strcmp(kPages[i].target, target)) page = &kPages[i];
    int count = cJSON_GetArraySize(values);
    if (!page) { if (final) { LOG("mod content: %s %s is not a page this mod knows; its %d value(s) skipped", category, target, count); t->missing += count; } return; }
    const cJSON* v;
    cJSON_ArrayForEach(v, values)
    {
        const PageRow* use = NULL;
        for (uint32_t i = 0; i < page->count; i++) if (!strcmp(page->rows[i].key, v->string)) use = &page->rows[i];
        if (!use || !cJSON_IsNumber(v)) { if (final) { LOG("mod content: %s %s has no field %s; skipped", category, target, v->string); t->missing++; } continue; }
        uint64_t ref = use->ref, round = 0, damage = 0;
        if (use->refKind >= 1)
        {
            if (!ReadU32("ProjectileWeaponComponentData", use->ref, 0, &round) || !round) { if (!final) t->waiting++; else { LOG("mod content: %s's round is not readable; %s skipped", target, v->string); t->missing++; } continue; }
            ref = round;
        }
        if (use->refKind == 2)
        {
            if (!ReadU32("ProjectileSettings", round, 0x3C, &damage) || !damage) { if (!final) t->waiting++; else { LOG("mod content: %s's damage is not readable; %s skipped", target, v->string); t->missing++; } continue; }
            ref = damage;
        }
        if (!Readable(use, ref)) { if (!final) t->waiting++; else { LOG("mod content: %s %s is not readable (is Scope of Authority on?); skipped", target, v->string); t->missing++; } continue; }
        if (!final) continue;
        if (Write(use, ref, v->valuedouble, target, v->string)) t->applied++; else t->refused++;
    }
}

/* ---- AR-23L Liberator Legacy (alazynoob.ar23l-backport), optional --------------------------------------------------
 * That mod adds the weapon and writes its own wiki stats (660 rpm, no burst) as load-time edits. This mod has no editor page
 * for it, so its values are applied by hand as live edits on the weapon's entity (found by its resource name), which sit over
 * the other mod's load-time edits whatever the load order, and are renewed if the game reloads its data. Nothing here needs
 * the Legacy: when it is not installed the values are skipped with one log line.
 * Burst replaces the first fire mode (auto): writing it into the third slot added burst as a third option. */
#define LEGACY_CATEGORY "mod:alazynoob/ar23l_backport/assault_rifle_legacy"
#define LEGACY_UNIT "alazynoob/ar23l_backport/assault_rifle_legacy"
/* kind: 0 a record of the weapon's own entity; 1 the round it fires (ProjectileSettings, from the weapon's ProjectileWeapon record);
 * 2 that round's damage (DamageInfo, from the round's damage id). The 1.1 backport fires a round and damage of its own. */
typedef struct { const char* key; const char* component; uint16_t offset; uint8_t type; uint8_t kind; } LegacyRow;
static const LegacyRow kLegacy[] = {
    {"fire_mode.modes.1", "WeaponDataComponentData", 0x90, HF_TYPE_U32}, /* fire_modes[0], the first mode (auto) becomes burst; the slot the Legacy mod zeroed (2) stays off */
    {"weapon.fire_rate", "ProjectileWeaponComponentData", 0x04 + 1 * 4, HF_TYPE_F32}, /* fire_rate[1], the default slot */
    {"weapon.sway", "WeaponDataComponentData", 0x68, HF_TYPE_F32},
    {"weapon.recoil_climb_horizontal", "WeaponDataComponentData", 0x1C, HF_TYPE_F32},
    {"weapon.recoil_climb_vertical", "WeaponDataComponentData", 0x20, HF_TYPE_F32},
    {"weapon.recoil_drift_horizontal", "WeaponDataComponentData", 0x00, HF_TYPE_F32},
    {"weapon.recoil_drift_vertical", "WeaponDataComponentData", 0x04, HF_TYPE_F32},
    {"damage.durable_damage", "DamageInfo", 8, HF_TYPE_I32, 2},
    {"damage.ap_direct", "DamageInfo", 12, HF_TYPE_U32, 2},
    {"damage.ap_slight", "DamageInfo", 16, HF_TYPE_U32, 2},
    {"damage.ap_large", "DamageInfo", 20, HF_TYPE_U32, 2},
    {"projectile.drag", "ProjectileSettings", 40, HF_TYPE_F32, 1},
    /* the armory's two names for one field: LoadoutEntry +12 is "Trait 1" and also "Displayed armor penetration" (F8 lists both) */
    {"presentation.traits.1", "LoadoutEntryComponentData", 12, HF_TYPE_U32},
    {"presentation.armor_penetration", "LoadoutEntryComponentData", 12, HF_TYPE_U32},
};

/* ---- Giblett's Laser Bushwhacker and Laser DMR (giblett.laser-bushwhacker, giblett.laser-dmr), optional -------------------
 * Beam weapons that are not stratagems, so ApplyStratagem has no page for them. Done by hand, the way the Legacy is: the weapon
 * is found by its resource name; its handling (spread, sway) is a live edit on its own WeaponData record, and its beam damage
 * is followed from the weapon: its BeamWeaponComponentData +0 is the beam type, that BeamSettings row +0x0C is a damage id,
 * and that DamageInfo row is edited (shared with whatever else uses the id, as a stats file would). Nothing here needs the
 * lasers: when one is not installed its values are skipped with one log line. */
#define LASER_BUSHWHACKER_CATEGORY "mod:giblett/laser_bushwhacker/laser_bushwhacker"
#define LASER_DMR_CATEGORY "mod:giblett/laser_dmr/laser_dmr"
/* The HELLDIVERS X DUNE warbond's CE-96 Lasgun (local.dune-weapons-backport, resource name dune/lasgun) is a beam weapon of the same
 * kind, so it takes the same route: its own WeaponData record for handling, and the damage row that mod names dune/row/2/535
 * (its beam dune/row/4/10 fires it) for damage. Skipped with one log line when that mod is not installed. */
#define DUNE_LASGUN_CATEGORY "mod:dune/lasgun"
typedef struct { const char* key; const char* component; uint16_t offset; uint8_t type; uint8_t damage; } BeamRow;
static const BeamRow kBeamRows[] = {
    {"weapon.horizontal_spread", "WeaponDataComponentData", 0x54, HF_TYPE_F32, 0},
    {"weapon.vertical_spread", "WeaponDataComponentData", 0x58, HF_TYPE_F32, 0},
    {"weapon.sway", "WeaponDataComponentData", 0x68, HF_TYPE_F32, 0},
    {"weapon.recoil_climb_horizontal", "WeaponDataComponentData", 0x1C, HF_TYPE_F32, 0},
    {"weapon.recoil_climb_vertical", "WeaponDataComponentData", 0x20, HF_TYPE_F32, 0},
    {"weapon.recoil_drift_horizontal", "WeaponDataComponentData", 0x00, HF_TYPE_F32, 0},
    {"weapon.recoil_drift_vertical", "WeaponDataComponentData", 0x04, HF_TYPE_F32, 0},
    /* the Laser Bushwhacker's cooling: it sets it once, in its own heat record (+0x80), and nothing rewrites it, unlike its heat per shot */
    {"heat.cool_per_second", "WeaponHeatComponentData", 0x80, HF_TYPE_F32, 0},
    {"beam.damage.damage.standard_damage", "DamageInfo", 0x04, HF_TYPE_I32, 1},
    {"beam.damage.damage.durable_damage", "DamageInfo", 0x08, HF_TYPE_I32, 1},
    {"beam.damage.damage.stagger", "DamageInfo", 0x20, HF_TYPE_U32, 1},
    {"beam.damage.damage.push_force", "DamageInfo", 0x24, HF_TYPE_U32, 1},
};

typedef struct { const char* unit; const char* damage[3]; } BeamDamageNames;
static const BeamDamageNames kBeamDamage[] = {
    {"giblett/laser_bushwhacker/laser_bushwhacker", {"giblett/laser_bushwhacker/beam_damage", "giblett/laser_bushwhacker/single_damage", NULL}},
    {"giblett/laser_dmr/laser_dmr", {"giblett/laser_dmr/beam_damage", NULL, NULL}},
    {"dune/lasgun", {"dune/row/2/535", NULL, NULL}},
};

#if MOD_CONTENT_FALCHION_HEAT
/* ---- LAS-23 Falchion heat per shot -----------------------------------------------------------------------------------
 * "heat.heat_per_shot" in the Laser Bushwhacker's category. The weapon's heat record is not edited: the Laser Bushwhacker keeps
 * its own heat per shot (heat_per_shot in laser-bushwhacker.ini, 15) in a variable of its own and writes that into +0x74 of the
 * held Falchion's heat record every time the game asks for the record. An edit of the record is put back at once, and a hook that
 * writes the record after it makes two writes on every call of a function the game's cooling step runs through; the first build of
 * this mod did that and the Falchion stopped cooling down. So the record and the game's functions are left alone, and the one
 * place the number comes from is changed instead: the variable, once. The Laser Bushwhacker then writes the new value itself.
 * The variable sits in that mod's data right before the focused shot's heat (the capacity x 1.05), so it is found as that pair of
 * floats (the Falchion's current heat per shot, then its capacity x 1.05) in the Laser Bushwhacker's module; if the pair is not
 * there exactly once, nothing is written. Looked at every HEAT_CHECK_SECONDS and written again if the Laser Bushwhacker put its
 * own value back (it sets the weapon up again when the game reloads its data). */
#define HEAT_CAPACITY_OFFSET 0x60u
#define HEAT_SHOT_OFFSET 0x74u
#define HEAT_MODULE "laser_bushwhacker.dll"
#define HEAT_CHECK_SECONDS 3.0f
#define HEAT_CHUNK 65536u
#define HEAT_TRIES 40 /* tries to find it after the Laser Bushwhacker; about two minutes */
static uintptr_t g_heatVar;       /* the Laser Bushwhacker's heat per shot variable; 0 until found */
static float g_heatWanted, g_heatFocus, g_heatWait;
static HfRef g_heatEntity;        /* the Falchion's entity */
static int g_heatPending, g_heatTries, g_heatFixes;
static char g_heatUnit[96];

static int NearFloat(float a, float b) { float d = a - b; return d > -0.001f && d < 0.001f; }

/* The module's image searched for the aligned pair (shot, focus): the number of places that hold it; the first in *at. */
static int HeatFind(uintptr_t base, size_t size, float shot, float focus, uintptr_t* at)
{
    static unsigned char buf[HEAT_CHUNK + 8];
    int hits = 0;
    for (size_t off = 0; off < size; off += HEAT_CHUNK)
    {
        size_t n = size - off < HEAT_CHUNK + 8 ? size - off : HEAT_CHUNK + 8;
        if (g_hf->read(base + off, buf, n) != 0) continue; /* a page that cannot be read holds no variable */
        for (size_t i = 0; i < HEAT_CHUNK && i + 8 <= n; i += 4)
        {
            float a, b;
            memcpy(&a, buf + i, 4);
            memcpy(&b, buf + i + 4, 4);
            if (NearFloat(a, shot) && NearFloat(b, focus)) { if (!hits) *at = base + off + i; hits++; }
        }
    }
    return hits;
}

/* One try at finding the variable and setting it: 1 done, 0 not yet (the Laser Bushwhacker may not have set itself up), -1 never. */
static int HeatTry(int first)
{
    HfField shotField = {"WeaponHeatComponentData", LAYOUT, HEAT_SHOT_OFFSET, 4, HF_TYPE_F32, 0};
    HfField capField = {"WeaponHeatComponentData", LAYOUT, HEAT_CAPACITY_OFFSET, 4, HF_TYPE_F32, 0};
    HfLiveValue shot, cap;
    if (!g_hf->get_live(g_mod, g_heatEntity, &shotField, &shot) || !g_hf->get_live(g_mod, g_heatEntity, &capField, &cap))
    { if (first) LOG("mod content: %s heat.heat_per_shot: the Falchion's heat record is not readable yet; trying again", g_heatUnit); return 0; }
    float now = (float)shot.now.number, focus = (float)cap.now.number * 1.05f;
    size_t size = 0;
    uintptr_t base = g_hf->module_base(HEAT_MODULE, &size), at = 0;
    if (!base || !size)
    { if (first) LOG("mod content: %s heat.heat_per_shot: %s is not loaded (yet); trying again", g_heatUnit, HEAT_MODULE); return 0; }
    int hits = HeatFind(base, size, now, focus, &at);
    if (hits == 0)
    { if (first) LOG("mod content: %s heat.heat_per_shot: the Laser Bushwhacker's heat per shot (%g, then %g) is not in its module yet; trying again", g_heatUnit, (double)now, (double)focus); return 0; }
    if (hits > 1)
    {
        LOG("mod content: %s heat.heat_per_shot skipped: the Laser Bushwhacker's heat per shot (%g, then %g) was found in %d places in its module, not one; "
            "nothing written (a Laser Bushwhacker other than 0.7.0?)", g_heatUnit, (double)now, (double)focus, hits);
        return -1;
    }
    g_heatFocus = focus;
    if (g_hf->write(at, &g_heatWanted, 4) != 0)
    { LOG("mod content: %s heat.heat_per_shot skipped: writing the Laser Bushwhacker's variable (%s + 0x%llx) was refused (%s)", g_heatUnit, HEAT_MODULE,
          (unsigned long long)(at - base), g_hf->last_log(g_mod)); return -1; }
    g_heatVar = at;
    g_heatWait = HEAT_CHECK_SECONDS;
    LOG("mod content: %s heat.heat_per_shot = %g (the Laser Bushwhacker's own value, %g before: %s + 0x%llx; its heat record and the game's functions are not touched; "
        "single shot only)", g_heatUnit, (double)g_heatWanted, (double)now, HEAT_MODULE, (unsigned long long)(at - base));
    return 1;
}

static void FalchionHeat(const char* unit, uint64_t entity, double value, Tally* t)
{
    if (value < 0.0 || value > 1000.0) { LOG("mod content: %s heat.heat_per_shot = %g is not a heat; skipped", unit, value); t->missing++; return; }
    if (g_heatVar || g_heatPending) return; /* in already, or on its way */
    snprintf(g_heatUnit, sizeof g_heatUnit, "%s", unit);
    g_heatWanted = (float)value;
    g_heatEntity = entity;
    int r = HeatTry(1);
    if (r == 1) t->applied++;
    else if (r < 0) t->refused++;
    else { g_heatPending = 1; g_heatTries = 1; g_heatWait = HEAT_CHECK_SECONDS; }
}

static void FalchionHeatTick(float dt)
{
    if (!g_heatVar && !g_heatPending) return;
    g_heatWait -= dt;
    if (g_heatWait > 0.0f) return;
    g_heatWait = HEAT_CHECK_SECONDS;
    if (g_heatPending)
    {
        int r = HeatTry(0);
        if (r != 0) g_heatPending = 0;
        else if (++g_heatTries > HEAT_TRIES)
        { g_heatPending = 0; LOG("mod content: %s heat.heat_per_shot skipped: the Laser Bushwhacker's heat per shot was not found in %d tries; nothing written", g_heatUnit, HEAT_TRIES); }
        return;
    }
    float var = 0.0f, next = 0.0f;
    if (g_hf->read(g_heatVar, &var, 4) != 0 || g_hf->read(g_heatVar + 4, &next, 4) != 0) return;
    if (var == g_heatWanted) return; /* in place */
    if (!NearFloat(next, g_heatFocus))
    {
        static int told;
        if (!told++) LOG("verify: the Laser Bushwhacker's heat per shot is %g, not %g, and the number after it is no longer the focused shot's heat (%g, not %g): the variable has moved; left alone",
            (double)var, (double)g_heatWanted, (double)next, (double)g_heatFocus);
        return;
    }
    if (g_hf->write(g_heatVar, &g_heatWanted, 4) != 0)
    {
        if (RewriteLineOk()) LOG("verify: the Laser Bushwhacker's heat per shot was back at %g and writing %g was refused (%s)", (double)var, (double)g_heatWanted, g_hf->last_log(g_mod));
        return;
    }
    g_heatFixes++;
    if (RewriteLineOk()) LOG("verify: REWRITTEN by another mod: the Laser Bushwhacker's heat per shot was back at %g; we set %g again (fix %d)", (double)var, (double)g_heatWanted, g_heatFixes);
}
#endif

static void ApplyBeamWeapon(const char* unit, const cJSON* values, int final, Tally* t)
{
    int count = cJSON_GetArraySize(values);
    uint64_t entity = g_hf->resource_hash(unit);
    HfLiveValue probe;
    HfField handling = {"WeaponDataComponentData", LAYOUT, 0x54, 4, HF_TYPE_F32, 0};
    if (!entity || !g_hf->get_live(g_mod, entity, &handling, &probe))
    {
        /* never counted as waiting: a laser that is not installed must not hold up the other values */
        if (final) { LOG("mod content: %s is not installed or not readable; its %d value(s) skipped", unit, count); t->missing += count; }
        return;
    }
    if (!final) return;
    /* The lasers add their own damage rows (add_damage) and fire them through a hooked beam type, so the weapon's record does not
     * lead to them; they are found by the names the laser mods gave them (find, HF_KIND_DAMAGE). Every row named is edited. */
    uint64_t ids[3] = {0, 0, 0};
    int nids = 0;
    for (size_t i = 0; i < sizeof kBeamDamage / sizeof kBeamDamage[0]; i++)
    {
        if (strcmp(kBeamDamage[i].unit, unit)) continue;
        for (int j = 0; j < 3 && kBeamDamage[i].damage[j]; j++)
        {
            uint64_t id = g_hf->find(HF_KIND_DAMAGE, kBeamDamage[i].damage[j]);
            LOG("mod content: %s damage row %s -> id %llu", unit, kBeamDamage[i].damage[j], (unsigned long long)id);
            if (id) ids[nids++] = id;
        }
    }
    const cJSON* v;
    cJSON_ArrayForEach(v, values)
    {
#if MOD_CONTENT_FALCHION_HEAT
        if (cJSON_IsNumber(v) && !strcmp(unit, &LASER_BUSHWHACKER_CATEGORY[4]) && !strcmp(v->string, "heat.heat_per_shot")) { FalchionHeat(unit, entity, v->valuedouble, t); continue; }
#endif
        const BeamRow* use = NULL;
        for (size_t i = 0; i < sizeof kBeamRows / sizeof kBeamRows[0]; i++) if (!strcmp(kBeamRows[i].key, v->string)) use = &kBeamRows[i];
        if (!use || !cJSON_IsNumber(v)) { LOG("mod content: %s has no field %s; skipped", unit, v->string); t->missing++; continue; }
        HfField field = {use->component, LAYOUT, use->offset, 4, use->type, 0};
        HfValue hv = {use->type, v->valuedouble, 0};
        if (!use->damage)
        {
            char what[200];
            snprintf(what, sizeof what, "%s %s", unit, use->key);
            if (g_hf->set_live(g_mod, entity, &field, &hv, 0)) { t->applied++; LOG("mod content: %s %s = %g", unit, use->key, v->valuedouble); Guard(entity, &field, &hv, 0, what); }
            else { t->refused++; LOG("mod content: %s %s = %g refused (%s)", unit, use->key, v->valuedouble, g_hf->last_log(g_mod)); }
            continue;
        }
        if (!nids) { LOG("mod content: %s beam damage rows were not found; %s skipped", unit, use->key); t->missing++; continue; }
        int ok = 0;
        for (int k = 0; k < nids; k++)
        {
            if (g_hf->set_live(g_mod, ids[k], &field, &hv, HF_LIVE_SHARED))
            {
                char which[240];
                ok++;
                snprintf(which, sizeof which, "%s %s (damage row %llu)", unit, use->key, (unsigned long long)ids[k]);
                Guard(ids[k], &field, &hv, HF_LIVE_SHARED, which);
            }
            else LOG("mod content: %s %s = %g refused on damage %llu (%s)", unit, use->key, v->valuedouble, (unsigned long long)ids[k], g_hf->last_log(g_mod));
        }
        if (ok) { t->applied++; LOG("mod content: %s %s = %g (%d damage row(s))", unit, use->key, v->valuedouble, ok); }
        else t->refused++;
    }
}

static void TextStart(void);
static void ApplyLegacy(const char* target, const cJSON* values, int final, Tally* t)
{
    int count = cJSON_GetArraySize(values);
    uint64_t entity = g_hf->resource_hash(LEGACY_UNIT);
    HfLiveValue probe;
    HfField modes = {"WeaponDataComponentData", LAYOUT, 0x90, 4, HF_TYPE_U32, 0};
    if (!entity || !g_hf->get_live(g_mod, entity, &modes, &probe))
    {
        /* never counted as waiting: a Legacy that is not installed must not hold up the other values */
        if (final) { LOG("mod content: AR-23L Liberator Legacy is not installed or not readable; its %d value(s) skipped", count); t->missing += count; }
        return;
    }
    if (!final) return;
    const cJSON* v;
    cJSON_ArrayForEach(v, values)
    {
        const LegacyRow* use = NULL;
        for (size_t i = 0; i < sizeof kLegacy / sizeof kLegacy[0]; i++) if (!strcmp(kLegacy[i].key, v->string)) use = &kLegacy[i];
        if (!use || !cJSON_IsNumber(v)) { LOG("mod content: %s has no field %s; skipped", target, v->string); t->missing++; continue; }
        HfField field = {use->component, LAYOUT, use->offset, 4, use->type, 0};
        double value = v->valuedouble;
        uint64_t target_entity = entity;
        if (use->kind >= 1)
        {
            uint64_t round = 0, damage = 0;
            if (!ReadU32("ProjectileWeaponComponentData", entity, 0, &round) || !round) { LOG("mod content: Legacy round is not readable; %s skipped", use->key); t->missing++; continue; }
            target_entity = round;
            if (use->kind == 2)
            {
                if (!ReadU32("ProjectileSettings", round, 0x3C, &damage) || !damage) { LOG("mod content: Legacy damage is not readable; %s skipped", use->key); t->missing++; continue; }
                target_entity = damage;
            }
        }
        if (!strcmp(use->key, "fire_mode.modes.1")) /* the file's value is the fire mode (3 = burst) */
        { HfLiveValue before; if (g_hf->get_live(g_mod, entity, &field, &before)) LOG("mod content: Legacy first fire mode was %g, setting %g (burst replaces auto)", before.now.number, value); }
        HfValue hv = {use->type, value, 0};
        if (g_hf->set_live(g_mod, target_entity, &field, &hv, use->kind ? HF_LIVE_SHARED : 0))
        {
            char what[160];
            t->applied++;
            LOG("mod content: Legacy %s = %g", use->key, value);
            snprintf(what, sizeof what, "Legacy %s", use->key);
            Guard(target_entity, &field, &hv, use->kind ? HF_LIVE_SHARED : 0, what);
        }
        else { t->refused++; LOG("mod content: Legacy %s = %g refused (%s)", use->key, value, g_hf->last_log(g_mod)); }
    }
    TextStart();
}

/* ---- AR-23L description text (experimental) -------------------------------------------------------------------------
 * The backport adds the weapon with its own description, which HellForge's SDK cannot change from another mod. When the
 * Legacy is installed this sweeps (until it finds and replaces the text, then stops) the process's private writable memory, a slice per tick, for that exact text (UTF-8 and
 * UTF-16) and writes ours over it in place, padded with spaces to the same length. Images (code and constants, including
 * the backport's and this mod's own copies) are never touched. Nothing is written if the text is not found. */
#define LEGACY_OLD_TEXT "The Liberty Day 2186 rifle, styled after the original Liberator, with its own magazines and scope: auto and semi, 660 rpm. Every squad member needs this mod and the updated live game."
#define LEGACY_NEW_TEXT "The Liberty Day 2186 rifle, styled after the original Liberator with its own magazines, scope, and historically accurate ammo-conserving burst fire mode."
#define TEXT_SWEEPS 2
#define TEXT_SLICE (4u << 20)
#define TEXT_GAP_SECONDS 15.0f
#define TEXT_CHUNK (1u << 20)
typedef struct { uintptr_t at; int wide, rewrites, unreadable, lost; } TextCopy; /* a copy of the description text this mod replaced */
#define MAX_TEXT_COPIES 8
static TextCopy g_textCopy[MAX_TEXT_COPIES];
static int g_ntextCopy, g_textArmed;
static char g_oldU8[256], g_newU8[256];
static wchar_t g_oldU16[256], g_newU16[256];
static size_t g_lenU8, g_lenU16;
static unsigned char g_chunk[TEXT_CHUNK + 1024];
static int g_textState, g_textSweeps, g_textReplaced, g_textRegions;
static uintptr_t g_scanAddr;
static float g_textWait;

static void TextStart(void)
{
    if (!MOD_CONTENT_TEXT_SWEEP || g_textState) return;
    snprintf(g_oldU8, sizeof g_oldU8, "%s", LEGACY_OLD_TEXT);
    snprintf(g_newU8, sizeof g_newU8, "%s", LEGACY_NEW_TEXT);
    g_lenU8 = strlen(g_oldU8);
    int a = MultiByteToWideChar(CP_UTF8, 0, LEGACY_OLD_TEXT, -1, g_oldU16, 256) - 1;
    int b = MultiByteToWideChar(CP_UTF8, 0, LEGACY_NEW_TEXT, -1, g_newU16, 256) - 1;
    if (a <= 0 || b <= 0 || (size_t)b > (size_t)a || strlen(g_newU8) > g_lenU8) { LOG("mod content: Legacy description text not used (new text too long)"); g_textState = 3; return; }
    g_lenU16 = (size_t)a;
    for (size_t i = (size_t)b; i < g_lenU16; i++) g_newU16[i] = L' ';
    for (size_t i = strlen(g_newU8); i < g_lenU8; i++) g_newU8[i] = ' ';
    g_newU8[g_lenU8] = 0;
    g_textState = 1; g_scanAddr = 0x10000; g_textSweeps = 0; g_textWait = 0.0f;
    LOG("mod content: Legacy description text: sweeping memory for the backport's text (experimental)");
}

static void TextPatch(uintptr_t at, const void* data, size_t len, const char* what)
{
    SIZE_T wrote = 0;
    if (WriteProcessMemory(GetCurrentProcess(), (LPVOID)at, data, len, &wrote) && wrote == len)
    {
        if (g_ntextCopy < MAX_TEXT_COPIES) { TextCopy c = {at, !strcmp(what, "UTF-16"), 0, 0, 0}; g_textCopy[g_ntextCopy++] = c; }
        g_textReplaced++; g_textState = 2; LOG("mod content: Legacy description text replaced (%s copy at %p); sweep stopped", what, (void*)at);
    }
    else LOG("mod content: Legacy description text found at %p but not writable", (void*)at);
}

/* The Legacy's description in one chunk of memory. */
static void TextScanChunk(uintptr_t base, size_t got)
{
    for (size_t i = 0; i + g_lenU8 <= got; i++)
    {
        unsigned char* p = (unsigned char*)memchr(g_chunk + i, 'T', got - g_lenU8 - i + 1);
        if (!p) break;
        i = (size_t)(p - g_chunk);
        if (!memcmp(p, g_oldU8, g_lenU8)) TextPatch(base + i, g_newU8, g_lenU8, "UTF-8");
    }
    size_t bytes16 = g_lenU16 * 2;
    for (size_t i = (((base + 1) & ~(uintptr_t)1) - base); i + bytes16 <= got; i += 2)
    {
        if (g_chunk[i] != 'T' || g_chunk[i + 1] != 0) continue;
        if (!memcmp(g_chunk + i, g_oldU16, bytes16)) TextPatch(base + i, g_newU16, bytes16, "UTF-16");
    }
}

/* One slice of a sweep: at most TEXT_SLICE bytes of private, writable, committed memory. */
static void TextSlice(void)
{
    size_t budget = TEXT_SLICE;
    size_t overlap = (g_lenU16 * 2 > g_lenU8 ? g_lenU16 * 2 : g_lenU8);
    while (budget)
    {
        MEMORY_BASIC_INFORMATION mbi;
        if (g_scanAddr >= (uintptr_t)0x7FFFFFFE0000ull || !VirtualQuery((LPCVOID)g_scanAddr, &mbi, sizeof mbi))
        {
            g_textSweeps++;
            LOG("mod content: Legacy description text sweep %d done: %d region(s) read, %d replacement(s) so far", g_textSweeps, g_textRegions, g_textReplaced);
            g_textRegions = 0;
            g_scanAddr = 0x10000;
            g_textWait = TEXT_GAP_SECONDS;
            if (g_textSweeps >= TEXT_SWEEPS) g_textState = 2;
            return;
        }
        uintptr_t start = (uintptr_t)mbi.BaseAddress, end = start + mbi.RegionSize;
        int ok = mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                 (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE));
        if (!ok) { g_scanAddr = end; continue; }
        if (g_scanAddr < start) g_scanAddr = start;
        size_t want = end - g_scanAddr;
        if (want > TEXT_CHUNK) want = TEXT_CHUNK;
        if (want > budget) want = budget;
        SIZE_T got = 0;
        if (ReadProcessMemory(GetCurrentProcess(), (LPCVOID)g_scanAddr, g_chunk, want, &got) && got >= g_lenU8) { TextScanChunk(g_scanAddr, got); if (g_scanAddr == start) g_textRegions++; }
        if (g_textState != 1) return; /* replaced: the sweep is over */
        budget = budget > want ? budget - want : 0;
        /* step back so a text that crosses a chunk edge is still seen, unless the region ends here */
        g_scanAddr += want;
        if (g_scanAddr < end && want > overlap) g_scanAddr -= overlap;
    }
}

static void TextTick(float dt)
{
    if (g_textState != 1) return;
    if (g_textWait > 0.0f) { g_textWait -= dt; return; }
    TextSlice();
    if (g_textState == 2 && g_ntextCopy && !g_textArmed) { g_textArmed = 1; VerifyArm("the AR-23L description text was replaced"); }
}

/* ==== VERIFY BEGIN ====================================================================================================
 * Every value this mod writes to another mod's content (a weapon, stratagem or beam another mod added) is read back right after
 * it is written, and then every VERIFY_SECONDS for VERIFY_CHECKS checks (3 s for 30 s), because some of those mods rewrite
 * their own rows a moment after this mod has set them (the ARC-11 Pylon Launcher's pass over its projectile rows runs about a
 * second after this mod's values go in). A value that is not what this mod set is put back and the rewrite is logged; the log
 * line begins "verify:". The window starts when the values are written, again when the game reloads its entity data (the mods
 * rewrite their rows then too), and when the AR-23L description text is replaced.
 * A value is only watched if it read back as written right after the write, so a difference later is someone else's change.
 * set_live is tried first; if the value is still not ours, the live edit is undone (set_live with no value) and set again, so
 * that HellForge has to write the row even if it skips a write it thinks it has already made.
 * The LAS-23 Falchion's heat per shot has its own check (FalchionHeatTick, every 3 s all session); its rewrites are logged here too. */
#define VERIFY_SECONDS 3.0f
#define VERIFY_CHECKS 10 /* x VERIFY_SECONDS = 30 s */
#define MAX_GUARD 192
#define MAX_REWRITE_LINES 300

typedef struct
{
    HfRef target;
    HfField field;
    HfValue value;
    uint32_t flags;
    char what[160];
    int rewrites, stuck, unreadable;
} Guarded;
static Guarded g_guard[MAX_GUARD];
static int g_nguard, g_guardNoBaseline, g_guardDropped;
static float g_verifyWait, g_verifyElapsed;
static int g_verifyLeft, g_verifyRound, g_verifyLines, g_verifyArms;
static int g_verifyRewrites, g_verifyHeld, g_verifyStuck, g_verifyUnreadable; /* totals over every window */

static int SameValue(uint32_t type, const HfValue* a, const HfValue* b)
{
    if (type == HF_TYPE_U64) return a->u64 == b->u64;
    if (type == HF_TYPE_F32) return (float)a->number == (float)b->number;
    return a->number == b->number;
}

/* 1 while the log still takes rewrite lines; the line that says the limit was reached is logged once. */
static int RewriteLineOk(void)
{
    if (g_verifyLines < MAX_REWRITE_LINES) { g_verifyLines++; return 1; }
    if (g_verifyLines == MAX_REWRITE_LINES) { g_verifyLines++; LOG("verify: %d rewrite lines logged; further ones are counted, not logged (the totals follow each window)", MAX_REWRITE_LINES); }
    return 0;
}

static int ReadsAs(const Guarded* w)
{
    HfLiveValue now;
    return g_hf->get_live(g_mod, w->target, &w->field, &now) && SameValue(w->field.type, &now.now, &w->value);
}

/* A value just written with set_live: watched from now on if it reads back as written. */
static void Guard(HfRef target, const HfField* field, const HfValue* value, uint32_t flags, const char* what)
{
    if (!MOD_CONTENT_VERIFY) return;
    HfLiveValue now;
    int readable = g_hf->get_live(g_mod, target, field, &now);
    if (!readable || !SameValue(field->type, &now.now, value))
    {
        g_guardNoBaseline++;
        if (!readable) LOG("verify: %s = %g could not be read back right after the write; not watched", what, value->number);
        else LOG("verify: %s = %g reads back as %g right after the write; not watched", what, value->number, now.now.number);
        return;
    }
    for (int i = 0; i < g_nguard; i++)
    {
        Guarded* w = &g_guard[i];
        if (w->target == target && w->field.offset == field->offset && !strcmp(w->field.component, field->component))
        { w->value = *value; w->flags = flags; snprintf(w->what, sizeof w->what, "%s", what); return; } /* the same field written again: the later value is the one kept */
    }
    if (g_nguard >= MAX_GUARD)
    {
        if (!g_guardDropped++) LOG("verify: more than %d values written; the rest are not watched", MAX_GUARD);
        return;
    }
    Guarded* w = &g_guard[g_nguard++];
    memset(w, 0, sizeof *w);
    w->target = target; w->field = *field; w->value = *value; w->flags = flags;
    snprintf(w->what, sizeof w->what, "%s", what);
}

/* The AR-23L description text's copies that were replaced: put back if the backport wrote its own text there again. */
static void TextVerify(int* rewritten, int* held, int* stuck, int* unreadable)
{
    for (int i = 0; i < g_ntextCopy; i++)
    {
        TextCopy* c = &g_textCopy[i];
        size_t len = c->wide ? g_lenU16 * 2 : g_lenU8;
        const void* ours = c->wide ? (const void*)g_newU16 : (const void*)g_newU8;
        const void* theirs = c->wide ? (const void*)g_oldU16 : (const void*)g_oldU8;
        unsigned char cur[1024];
        SIZE_T got = 0;
        if (len == 0 || len > sizeof cur) continue;
        if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)c->at, cur, len, &got) || got != len)
        {
            (*unreadable)++;
            if (!c->unreadable++ && RewriteLineOk()) LOG("verify: the AR-23L description text (%s copy at %p) could not be read at check %d; the memory may be gone", c->wide ? "UTF-16" : "UTF-8", (void*)c->at, g_verifyRound);
            continue;
        }
        if (!memcmp(cur, ours, len)) continue;
        (*rewritten)++;
        c->rewrites++;
        if (!memcmp(cur, theirs, len))
        {
            SIZE_T wrote = 0;
            int ok = WriteProcessMemory(GetCurrentProcess(), (LPVOID)c->at, ours, len, &wrote) && wrote == len;
            if (RewriteLineOk()) LOG("verify: REWRITTEN by another mod (check %d, %.0f s after our write): the AR-23L description text (%s copy at %p) is the backport's own text again; %s",
                g_verifyRound, (double)g_verifyElapsed, c->wide ? "UTF-16" : "UTF-8", (void*)c->at, ok ? "put back" : "could NOT be put back (write refused)");
            if (ok) (*held)++; else (*stuck)++;
        }
        else
        {
            (*stuck)++;
            if (!c->lost++ && RewriteLineOk()) LOG("verify: the AR-23L description text (%s copy at %p) holds neither our text nor the backport's at check %d; left alone (the text may have moved)",
                c->wide ? "UTF-16" : "UTF-8", (void*)c->at, g_verifyRound);
        }
    }
}

static void VerifyCheck(void)
{
    g_verifyRound++;
    int rewritten = 0, held = 0, stuck = 0, unreadable = 0;
    for (int i = 0; i < g_nguard; i++)
    {
        Guarded* w = &g_guard[i];
        HfLiveValue now;
        if (!g_hf->get_live(g_mod, w->target, &w->field, &now))
        {
            unreadable++;
            if (!w->unreadable++ && RewriteLineOk()) LOG("verify: %s could not be read at check %d; trying again at the next", w->what, g_verifyRound);
            continue;
        }
        if (SameValue(w->field.type, &now.now, &w->value)) continue;
        rewritten++;
        w->rewrites++;
        if (RewriteLineOk()) LOG("verify: REWRITTEN by another mod (check %d, %.0f s after our write): %s: we set %g, found %g; the base is %g (%s)",
            g_verifyRound, (double)g_verifyElapsed, w->what, w->value.number, now.now.number, now.base.number, now.mod ? now.mod : "the game's own");
        const char* how = "set_live";
        int accepted = g_hf->set_live(g_mod, w->target, &w->field, &w->value, w->flags);
        int ok = accepted && ReadsAs(w);
        if (!ok)
        {
            g_hf->set_live(g_mod, w->target, &w->field, NULL, w->flags); /* undo, so that the next write is a change HellForge has to make */
            how = "undo, then set_live";
            accepted = g_hf->set_live(g_mod, w->target, &w->field, &w->value, w->flags);
            ok = accepted && ReadsAs(w);
        }
        if (ok) { held++; if (RewriteLineOk()) LOG("verify:   put back (%s): %s = %g", how, w->what, w->value.number); }
        else
        {
            stuck++;
            w->stuck++;
            HfLiveValue after;
            double found = g_hf->get_live(g_mod, w->target, &w->field, &after) ? after.now.number : 0.0;
            if (RewriteLineOk()) LOG("verify:   NOT put back: %s still reads %g after set_live and after undo, then set_live%s%s", w->what, found,
                accepted ? "" : "; HellForge refused: ", accepted ? "" : g_hf->last_log(g_mod));
        }
    }
    TextVerify(&rewritten, &held, &stuck, &unreadable);
    g_verifyRewrites += rewritten; g_verifyHeld += held; g_verifyStuck += stuck; g_verifyUnreadable += unreadable;
    LOG("verify: check %d of %d (%.0f s): %d value(s) watched, %d rewritten by another mod, %d put back, %d not put back, %d unreadable",
        g_verifyRound, VERIFY_CHECKS, (double)g_verifyElapsed, g_nguard, rewritten, held, stuck, unreadable);
}

static void VerifySummary(void)
{
    LOG("verify: window over after %d check(s): %d value(s) watched (%d more not watched: they did not read back as written), %d rewrite(s) by another mod so far in all windows, %d put back, %d not put back, %d unreadable",
        g_verifyRound, g_nguard, g_guardNoBaseline, g_verifyRewrites, g_verifyHeld, g_verifyStuck, g_verifyUnreadable);
    for (int i = 0; i < g_nguard; i++)
        if (g_guard[i].rewrites || g_guard[i].unreadable)
            LOG("verify:   %s: rewritten %d time(s) so far, %d not put back, unreadable %d time(s)", g_guard[i].what, g_guard[i].rewrites, g_guard[i].stuck, g_guard[i].unreadable);
    for (int i = 0; i < g_ntextCopy; i++)
        if (g_textCopy[i].rewrites)
            LOG("verify:   the AR-23L description text (%s copy at %p): rewritten %d time(s) so far", g_textCopy[i].wide ? "UTF-16" : "UTF-8", (void*)g_textCopy[i].at, g_textCopy[i].rewrites);
}

static void VerifyArm(const char* why)
{
    if (!MOD_CONTENT_VERIFY) return;
    if (!g_nguard && !g_ntextCopy) { LOG("verify: nothing to watch (%s)", why); return; }
    g_verifyLeft = VERIFY_CHECKS;
    g_verifyWait = VERIFY_SECONDS;
    g_verifyElapsed = 0.0f;
    g_verifyRound = 0;
    g_verifyArms++;
    LOG("verify: %s: watching %d value(s)%s every %.0f s for %.0f s (window %d)", why, g_nguard, g_ntextCopy ? " and the AR-23L description text" : "",
        (double)VERIFY_SECONDS, (double)(VERIFY_SECONDS * VERIFY_CHECKS), g_verifyArms);
}

static volatile int g_rearm; /* set by the data-reload events (the loader's thread); the window is opened on the game thread, here */

static void VerifyTick(float dt)
{
    if (g_rearm)
    {
        int why = g_rearm;
        g_rearm = 0;
        VerifyArm(why == 1 ? "the game reloaded its entity data" : "the game reloaded its projectile data");
    }
    if (g_verifyLeft <= 0) return;
    g_verifyElapsed += dt;
    g_verifyWait -= dt;
    if (g_verifyWait > 0.0f) return;
    g_verifyWait = VERIFY_SECONDS;
    VerifyCheck();
    if (--g_verifyLeft == 0) VerifySummary();
}
/* ==== VERIFY END ====================================================================================================== */

/* Fields copied from one record to another in the running game, so the copy always matches the source as the game (and
 * HellForge) has it. The G-109 Urchin's detonation damage takes the G-23 Stun's Status 1; its Status 2 is in
 * hellforge-stats.json (your G-23 values), since HellForge may still be applying the G-23's there when this runs. */
typedef struct { const char* what; const char* component; uint64_t from, to; uint16_t offset; uint8_t type; } Copy;
static const Copy kCopies[] = {
    {"G-23 Stun -> G-109 Urchin explosion.damage.status_1_type", "DamageInfo", 279, 280, 44, HF_TYPE_U32},
    {"G-23 Stun -> G-109 Urchin explosion.damage.status_1_strength", "DamageInfo", 279, 280, 48, HF_TYPE_F32},
};

static void ApplyCopies(int final, Tally* t)
{
    if (!MOD_CONTENT_COPIES) return;
    for (size_t i = 0; i < sizeof kCopies / sizeof kCopies[0]; i++)
    {
        const Copy* c = &kCopies[i];
        HfField field = {c->component, LAYOUT, c->offset, 4, c->type, 0};
        HfLiveValue from;
        if (!g_hf->get_live(g_mod, c->from, &field, &from))
        {
            if (!final) t->waiting++;
            else { LOG("mod content: %s: the source is not readable; skipped", c->what); t->missing++; }
            continue;
        }
        if (!final) continue;
        HfValue v = {c->type, from.now.number, 0};
        if (g_hf->set_live(g_mod, c->to, &field, &v, 0)) { t->applied++; LOG("mod content: %s = %g", c->what, from.now.number); }
        else { t->refused++; LOG("mod content: %s = %g refused (%s)", c->what, from.now.number, g_hf->last_log(g_mod)); }
    }
}

/* One pass: final 0 only checks that everything is readable (counting what is not); final 1 writes and logs. */
static Tally Pass(int final)
{
    Tally t = {0, 0, 0, 0};
    ApplyCopies(final, &t);
    const cJSON* category;
    cJSON_ArrayForEach(category, g_values)
    {
        if (!category->string || strncmp(category->string, "mod:", 4) || !cJSON_IsObject(category)) continue;
        const cJSON* target;
        cJSON_ArrayForEach(target, category)
        {
            if (!cJSON_IsObject(target)) continue;
            if (!strcmp(category->string, "mod:giblett.scope-of-authority")) ApplyWeapon(category->string, target->string, target, final, &t);
            else if (!strcmp(category->string, LEGACY_CATEGORY)) ApplyLegacy(target->string, target, final, &t);
            else if (!strcmp(category->string, LASER_BUSHWHACKER_CATEGORY) || !strcmp(category->string, LASER_DMR_CATEGORY) ||
                     !strcmp(category->string, DUNE_LASGUN_CATEGORY)) ApplyBeamWeapon(category->string + 4, target, final, &t);
            else ApplyStratagem(category->string + 4, target, final, &t);
        }
    }
    return t;
}

static void Attempt(void)
{
    ReadContent();
    Tally check = Pass(0);
    if (check.waiting && g_waited < GIVE_UP_SECONDS) return; /* not all readable yet: again in a second */
    Tally t = Pass(1);
    LOG("mod content: %d value(s) applied, %d refused by HellForge, %d skipped (see above)%s", t.applied,
        t.refused, t.missing, check.waiting ? "; some were still not readable after waiting" : "");
    g_state = 2;
    VerifyArm("values written");
}

void ModContentTick(float dt)
{
    TextTick(dt);
#if MOD_CONTENT_FALCHION_HEAT
    FalchionHeatTick(dt);
#endif
    VerifyTick(dt);
    if (g_state != 1) return;
    g_waited += dt;
    g_wait -= dt;
    if (g_wait > 0.0f) return;
    g_wait = RETRY_SECONDS;
    Attempt();
}

static void Ready(void)
{
    if (g_state == 0 && g_entitiesReady && g_projectilesReady && g_values) { g_state = 1; g_wait = 0.0f; g_waited = 0.0f; }
}
static void EntitiesReady(HfMod* mod, HfEvent event, void* user)
{
    g_entitiesReady = 1;
    Ready();
    if (g_state == 2) g_rearm = 1; /* the game thread opens the window (VerifyTick) */
}
static void ProjectilesReady(HfMod* mod, HfEvent event, void* user)
{
    g_projectilesReady = 1;
    Ready();
    if (g_state == 2) g_rearm = 2;
}

void ModContentInit(const HfApi* hf, HfMod* mod)
{
    g_hf = hf; g_mod = mod;
    if (hf->version < 7 || hf->size < offsetof(HfApi, content) + sizeof(void*)) { LOG("mod content: needs HellForge's mod SDK 7; skipped"); return; }
    g_values = ReadValues();
    if (!g_values) return;
    hf->on(mod, HF_EVENT_ENTITIES_READY, EntitiesReady, NULL);
    hf->on(mod, HF_EVENT_PROJECTILES_READY, ProjectilesReady, NULL);
}
