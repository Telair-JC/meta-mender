# Changelog

Every value is listed old → new on the [Complete patch notes](https://telair-jc.github.io/helldivers-hotfixer/). "Old" is the game's own value.

## 0.9.8.1 (beta)

Changes below are listed from 0.9.8 to 0.9.8.1. The pack's other five mods stay at 0.9.8.

- GR-8 Recoilless Rifle, HEAT round reworked. The rocket breaks an armor plate, then shrapnel damages what is under it:
  - New: 0.1 seconds after the hit, a second blast throws 10 pieces of shrapnel forward in a 4.5 degree cone. Each piece deals 250 damage (durable 250), with armor penetration 8 at direct and slight angles, 7 at large and 6 at extreme angles.
  - Direct-hit damage 2850 → 2350 (durable 2850 → 2350)
  - Direct-hit armor penetration 16 → 8 at direct, slight and large angles
  - The round goes off where it hits again, as in the game. In 0.9.8 its blast waited until the shell stopped.
  - The HE round is unchanged.
- The shrapnel (on or off, pieces, cone angle, delay) can be changed on the GR-8's page in HellForge's F8 menu. In co-op, everyone needs the same values.
- Fixed: Meta Mender made the Vanilla Plus Megapack's Foliage Pass-Through switch itself off.
- Needs a HellForge nightly with mod SDK 23 or newer, as Arsenal Augmenter already does.

## 0.9.8 (beta)

- No changes, revision changed to keep parity with modpack

## 0.9.7 (beta)

Changes below are listed from 0.9.6 to 0.9.7.

- R/40-K Hot-Shot Marksman Rifle: damage 320 → 480, durable damage 40 → 120
- LAS-58 Talon: durable damage 25 → 33
- MGX-42 Bullet Storm: fire rate 1300 → 1200 rpm
- S-11 Speargun and ARC-11 Pylon Launcher (Beelzebub's Stratagem Pack): damage 1200 → 1050, durable damage 1000 → 840

## 0.9.6 (beta)

- Eagle Napalm Airstrike: cooldown 15 → 12 s, like the other Eagles
- Newer HellForge versions now warn on the Mods page when Weakpoint Wrangler is missing or switched off, since the two are required together

## 0.9.5 (beta)

- LAS-22 Shear (Helldrivers Warbond mod): faster wind-up, like the LAS-5 Scythe's. Applied only while that mod is on.
  - Standard Heatsink: charge needed 100 → 40, charge gained 300 → 400 per second, charge lost when idle 100 → 800 per second
  - High Capacity Heatsink: charge needed 100 → 40, charge gained 300 → 400 per second, charge lost when idle 500 → 400 per second
  - Rapid Heatsink: charge needed 100 → 40, charge lost when idle 50 → 400 per second
- Orbital Plasma Barrage (Beelzebub's Stratagem Pack): fixed its changes never applying (salvos 6 → 8, time between salvos 2.0 → 0.5 s, scatter 27 → 25 m)
- Changes to weapons and stratagems from other mods are now checked for 30 seconds after they are made and put back if the other mod overwrites them. This fixes the ARC-11 Pylon Launcher's spear losing its new blast when its fuse ends.

## 0.9.1 (beta)

- AC-8 Autocannon: direct-hit stagger 30 → 40
- G-8 Immolation: explosion armor penetration (direct) 0 → 4
- G-10 Incendiary: explosion armor penetration (direct) 3 → 4 (the Automaton conscript's incendiary grenade shares this record, so it changes too)
- G-13 Incendiary Impact: explosion armor penetration (direct) 3 → 4

## 0.9.0 (beta)

Initial release. Meta Mender is the game-balance mod of the Helldivers Hotfixer Modpack: damage, durable damage, armor penetration, stagger, fire rate, projectiles, ammo, reloads and heat on weapons; throwables, stratagems and equipment; armor passives and boosters; enemies; and mission difficulty. Weapon handling (recoil, spread, sway, ergonomics and crosshairs) belongs to Gunplay Governor and attachments to Arsenal Augmenter. Both are listed on the [Vanilla+ patch notes](https://telair-jc.github.io/helldivers-hotfixer/vanilla-plus.html). Required together with Weakpoint Wrangler.

### Includes
- Optional support for Giblett's Laser Bushwhacker and Laser DMR (damage and the Falchion's heat per shot set by code; skipped if not installed)
- Optional support for the HELLDIVERS X DUNE warbond's CE-96 Lasgun (damage set by code; skipped if not installed)
- Optional AR-23L Liberator Legacy support
- Difficulty 8–11: despawn start, patrol gate and roaming gate values
- R-40 Sightliner Extended magazine tuning (Scope of Authority Backport)
- LAS-12 Sai: the Focusing lens sets spread to 15 instead of 75 (set by code)
