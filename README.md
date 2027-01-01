# Meta Mender

The core of the rebalance modpack.

Part of the **Helldivers Hotfixer Modpack**, a set of HellForge mods for Helldivers 2 ([github.com/Telair-JC/helldivers-hotfixer](https://github.com/Telair-JC/helldivers-hotfixer)). Required together with Weakpoint Wrangler. Included in: Complete Experience.

**Version 0.9.8.1 (beta).** Patch notes: [Complete](https://telair-jc.github.io/helldivers-hotfixer/complete.html), [Vanilla+](https://telair-jc.github.io/helldivers-hotfixer/vanilla-plus.html). Per-mod changes: [CHANGELOG.md](CHANGELOG.md).

## What it does

- The hardest difficulties get more enemies. Difficulties 7–10 have bigger encounter and guard budgets and more frequent, more simultaneous patrols, to offset the power creep in equipment. Original Difficulty 10 settings now sit between 8 & 9, and 10 becomes a bridge to the HellForge Difficulty 11 missions.
- Light enemy tuning. Charger leg flesh is more fragile, Impaler tentacles can be killed, and Alpha Commanders & Warriors bleed out slightly faster. Wretches can be killed via headshots, but bleed out slowly when downed. Enemy death explosion blast radii are smaller and less annoying.
- Narrows the gap between the best and worst gear. Underperformers are raised toward the meta picks instead of the meta being pulled down, so more weapons, grenades and stratagems are worth taking.
- Ballistic primaries get the biggest weapon rework. They had fallen behind the explosive primaries and fire/chemical weapons. Most now hit harder, penetrate more armor and stagger more, depending on their role. The Liberator family fires faster, and the heavier rifles fire slower to balance their bigger hits.
- Ballistic secondaries are more able to compete with their explosive counterparts through damage, accuracy, and ammo increases. Re-Educator reworked to better fill a crowd control niche.
- Support weapons are retuned across all five groups. Plasma weapons get more demolition force, and the flamethrowers' fire application and damage per minute are matched to the Cremator. The Railgun returns to (nearly) its former glory, with a fully charged shot able to over-penetrate and kill Charger legs in a single shot. Anti-Materiel Rifle is better at dealing with material. Laser Cannon has a more defined role for clearing chaff and elite enemies.
- Grenades reworked across the board to meet the power level of the best performers, being pushed more to the role of a more powerful and limited resource. Grenades are slightly more plentiful on average (to offset Supply Bag changes), Stun Grenades work against more large enemies, and Frag/Explosive grenades are worth using.
- Stratagems are retuned. Many Orbital cooldowns are shortened, Eagles have shorter cooldowns, Expendables have more uptime. Sentries, Orbitals, Companions, Backpacks, and Shields have all received some tuning to give them more distinct roles.
- Limited and targeted nerfs to a handful of balance-warping equipment, with the Supply Bag being most notable (now holding 2 supplies instead of 4).
- Ammo and reloads generally improved. Many weapons carry more spare magazines and reload slightly faster. Ammo for the Ultimatum, Breacher, Missile Pistol, Grenade Pistol and stims is slightly more plentiful to adapt to Supply Bag changes.
- A handful of armor passives and boosters are also adjusted: Reduced Signature, Scout, Surplus EAT Allocation, and the Sample Scanner and Sample Extricator.
- More gear can handle objectives. The Plasma primary and secondary weapons, Bolt Pistol, JAR-5 Dominator, and the Re-Educator can now destroy bug holes, bot fabricators and warp ships.

## Code

Besides the stats files, a small code part (src/meta_mender.c) makes the Bile Titan, Spore Burst Bile Titan, Impaler, Factory Strider spawners and Vox Engine stunnable, and sets the G-6 Frag and TM-1 Lure Mine shrapnel to 400. The aiming of the Factory Strider and the Vox Engine can be disrupted by Stun Grenades, but this does not prevent them from firing. Another (src/mod_content.c) applies the values for weapons and stratagems that other mods add, then reads each one back for 30 seconds and puts it back if the other mod changed it. A third (src/lens_focus.c) sets the LAS-12 Sai's Focusing lens spread to 15. A fourth (src/shear_windup.c) sets the LAS-22 Shear's wind-up, for each of its heat sinks. A fifth (src/recoilless.c) gives the GR-8 Recoilless Rifle's HEAT round a second blast that throws shrapnel forward 0.1 seconds after the hit. It uses the game's own explosion delay, as the Eagle 500kg Bomb does.

The shrapnel on or off, the number of pieces, the cone and the delay are on the GR-8's page in the F8 menu. They are saved in `mods\meta-mender-recoilless.ini`, which HellForge does not compare between players: in co-op, everyone needs the same values.

## Other mods it tunes when they are installed

Giblett's Laser Bushwhacker, Laser DMR, Rail Tank, Laser Tank, AMW-20 Apex, LAS-44 Nova, Incinerator, Pylon Launcher, Incendiary Gatling Barrage, Orbital Arc Barrage and Orbital Plasma Barrage; Scope of Authority's R-40 Sightliner and P-44 Mist; the Stratagem Compendium's Orbital Gas Barrage, Orbital EMS Barrage and HMG Sentry; the HELLDIVERS X DUNE warbond's CE-96 Lasgun; the Helldrivers Warbond's LAS-22 Shear; and the AR-23L Liberator Legacy. Nothing here needs them: a mod that is not installed has its values skipped with one log line.

## Install

Needs a HellForge nightly with mod SDK 23 or newer.

1. Put `meta-mender-0.9.8.1.zip` in `<HellForge>\mods` (keep it as the zip).
2. Switch it on on the Mods page.
3. Play. Changes apply to the next session.

### Load order

No order is needed against the pack's other mods. Where two mods change the same stat, the one higher up the Mods page wins.

### Co-op

Flagged as a shared gameplay mod: every player in a lobby must run the same copy. HellForge compares gameplay mods between the players and refuses a join when the files differ; MOD SYNC can offer a joiner the host's copy.

## Log

`mod-local.meta-mender.log` (under the CONSOLE page's log folder). It lists every value applied, refused or skipped, and every value another mod rewrote after it was set.

## Credits

- Written for the Helldivers Hotfixer Modpack by Telair.
- Values for weapons and stratagems added by other mods are for those mods by their authors (Giblett, SkyeShade, alazynoob); they are changed only while installed.
- cJSON (MIT, Dave Gamble) parses the values files; its licence is in cJSON-LICENSE.txt.

## Repo layout

```
meta-mender/ the mod folder: hellforge-mod.json, hellforge-stats.json, mod-content-stats.json, src/ (meta_mender.c, mod_content.c, lens_focus.c, lens_focus.h, shear_windup.c, recoilless.c, mod_pages.h, cJSON), icon.png
CHANGELOG.md
LICENSE
```

License: MIT, see `LICENSE`.

## Releasing (maintainers)

Nothing in this mod holds the game's own bytes. Use **Prepare for sharing** (or `prepare-for-sharing.bat`) all the same, so every mod in the pack is zipped the same way, and upload `<HellForge>\exports\meta-mender-0.9.8.1.zip` to the Release.
