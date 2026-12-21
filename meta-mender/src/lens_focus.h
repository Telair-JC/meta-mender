/* Focus Lens spread: the parts that touch no game code and no Windows API (the writes go through two callbacks), so they can be tested
 * on their own. lens_focus.c has the hook-up to HellForge's set_stat. */
#ifndef LENS_FOCUS_H
#define LENS_FOCUS_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define LF_HASH 0xA188CBB5913FBD63ull   /* the Focus Lens (laser_blaster_focus)'s resource hash */
#define LF_RECORD 278                   /* its settings index in the game's entity delta table (HellForge's attachment catalogue) */
#define LF_FIELDS 2
#define LF_NEW 15.0f                    /* what the game's data holds is 75 */
#define LF_RETRY_SECONDS 2.0f           /* between tries, while HellForge's delta table is not loaded yet */
#define LF_MAX_TRIES 30                 /* then it stops (one minute) */
#define LF_MAX_REFUSALS 5               /* refusals of one field, for any other reason, before it stops */
#define LF_WHY 220                      /* the longest reason kept (HellForge's log line) */

/* Where the two spread words are. HellForge's attachment catalogue names the lens's ergonomics modifier: byte 181621 of the game's entity
 * delta table (component 236, member 960). The Sai Attachment Probe's dump of the lens's data shows the two 75.0 words 12 and 8 bytes
 * before it (600.0, the RPM, 20 bytes before it), and HellForge's component map puts WeaponDataComponentData (component 236)'s
 * horizontal_spread at +84 and vertical_spread at +88. So the fields are 236:84 and 236:88 at bytes 181609 and 181613. HellForge's set_stat
 * finds a field by component, member and byte offset in the game's own delta table, and refuses (writing nothing, and saying so in the
 * mod's log) when no 4-byte delta of that record matches all three, so a wrong guess here cannot change a wrong place. HellForge's
 * get_stat cannot read these two fields (its snapshot holds only the lens's ergonomics), so they are written without a read: the line
 * HellForge logs for each change ("live set EntityDelta ...") shows the value it replaced. */
#define LF_ERGONOMICS_OFFSET 181621u
typedef struct { const char* name; const char* component; uint32_t offset; } LfField;
static const LfField kLfFields[LF_FIELDS] = {
    {"horizontal spread", "236:84", LF_ERGONOMICS_OFFSET - 12u},
    {"vertical spread", "236:88", LF_ERGONOMICS_OFFSET - 8u},
};

/* Sets the field to value. 1 when HellForge accepted the change. 0 when it refused. -1 when it refused because its table is not loaded
 * yet (try again later). With 0 or -1, why holds HellForge's own reason (the line it logged), or "". */
typedef int (*LfSetFn)(void* ctx, int field, float value, char* why, size_t whySize);
typedef void (*LfLogFn)(void* ctx, const char* text);

enum { LF_TODO = 0, LF_SET, LF_LEFT };

typedef struct
{
    int state[LF_FIELDS], refused[LF_FIELDS];
    int pending, tries;
    float wait;
    char why[LF_FIELDS][LF_WHY];   /* HellForge's last reason, for each field */
} LfState;

/* Start (or start again, after the game reloaded its entity data): the next lf_tick tries at once. */
static inline void lf_arm(LfState* s)
{
    memset(s, 0, sizeof *s);
    s->pending = 1;
}

/* One call per game frame. Returns 1 when it tried this call, 0 when it had nothing to do (the whole cost of a frame once the two
 * fields are done: one test). A field HellForge says is not loaded yet is tried again every LF_RETRY_SECONDS, LF_MAX_TRIES times at
 * most; a field HellForge refuses for another reason is tried LF_MAX_REFUSALS times at most. Either way, the log line that ends the
 * trying carries HellForge's own reason. */
static inline int lf_tick(LfState* s, float dt, LfSetFn set, LfLogFn log, void* ctx)
{
    int open = 0;
    char text[LF_WHY + 220];
    if (!s->pending) return 0;
    s->wait -= dt;
    if (s->wait > 0.0f) return 0;
    s->wait = LF_RETRY_SECONDS;
    s->tries++;
    for (int f = 0; f < LF_FIELDS; f++)
    {
        const LfField* d = &kLfFields[f];
        char why[LF_WHY];
        int r;
        if (s->state[f] != LF_TODO) continue;
        why[0] = 0;
        r = set(ctx, f, LF_NEW, why, sizeof why);
        if (r > 0)
        {
            s->state[f] = LF_SET;
            snprintf(text, sizeof text, "Focus Lens spread: the %s set to %g (set_stat EntityDelta %s +%u, record %d; HellForge's line above shows the value it replaced); a Sai takes it when it is next built",
                d->name, (double)LF_NEW, d->component, (unsigned)d->offset, LF_RECORD);
            log(ctx, text);
            continue;
        }
        snprintf(s->why[f], sizeof s->why[f], "%s", why);
        if (r == 0 && ++s->refused[f] >= LF_MAX_REFUSALS)
        {
            s->state[f] = LF_LEFT;
            snprintf(text, sizeof text, "Focus Lens spread: HellForge refused the %s (set_stat EntityDelta %s +%u, record %d) %d times; the lens's spread stays as the game has it. HellForge said: %s",
                d->name, d->component, (unsigned)d->offset, LF_RECORD, s->refused[f], s->why[f][0] ? s->why[f] : "(no reason given)");
            log(ctx, text);
            continue;
        }
        open++;
    }
    if (!open) s->pending = 0;
    else if (s->tries >= LF_MAX_TRIES)
    {
        s->pending = 0;
        for (int f = 0; f < LF_FIELDS; f++)
        {
            if (s->state[f] != LF_TODO) continue;
            snprintf(text, sizeof text, "Focus Lens spread: the %s could not be changed in %d tries; the lens's spread stays as the game has it. HellForge said: %s",
                kLfFields[f].name, s->tries, s->why[f][0] ? s->why[f] : "(no reason given)");
            log(ctx, text);
        }
    }
    return 1;
}

#endif
