# How Junon Colosseum works

The finished design, as a reference for modders. For the story of how it was built, see
[HOW-WE-BUILT-IT.md](HOW-WE-BUILT-IT.md). Every claim here comes from a dated observation in our development log;
anything not yet seen in the game is marked.

**How sure:** ✅ seen working in the game · 🟡 partly seen, or built and not yet checked in the game

## The parts

| Part | Where | What it does |
| --- | --- | --- |
| Data archive `JunonColosseum_999_P` | `experiments/junon-foyer/data/` (spec), `Build-Foyer.ps1` | New and changed table rows, a copy of an arena level pair, the menu backdrop texture |
| Lua scripts | `experiments/junon-foyer/ue4ss/JunonColosseum/Scripts/` | The gate, the foyer board, level loading, rank rules, infusions, branding |
| Native helper `dlls/main.dll` | `experiments/junon-foyer/native/src/main.cpp` | Game calls Lua can't make safely: level loads, arena readiness, round shuffles, accessory infusions |
| Generators | `experiments/junon-foyer/tools/` | Turn the design files into table rows and Lua data |
| Tests | `experiments/junon-foyer/tests/` | Offline tests of the Lua and generators (180 at the last count) |

The design lives in two files: `data/course-design.json` (courses, round pools, rank rules, rewards, music) and
`data/buffs.json` (the Mako infusions). `tools/apply_course_design.py` writes both into the table spec
`data/junon-arena.json` and the generated Lua data `Scripts/buffwheel_data.lua`. Edit the design files, never the
generated ones.

## Tables

The archive replaces whole tables, so another mod that replaces one of these conflicts with it: the game takes ours,
and the other mod's changes to that table don't show.

The archive also registers every table, with the game's own load record (`data/epic-1.005/table-store.json`: one export,
one export bundle). The loader takes a package's bytes from one archive and its record from the archives' registrations.
Most mod tools split a table into two bundles and register that. Up to 1.2.6 our tables weren't registered, so beside
such a mod ours could be read with its two-bundle record, and the game stopped at start-up. ✅

| Table | Our rows | What for |
| --- | --- | --- |
| `Colosseum` | 14 courses, `COL30_JUNON_01_Free_Col` to `_14_` | The courses, with their round lists, rewards and unlock flags. ✅ |
| `ColosseumPositionData` | `POS_Mod_JunonColosseum` | Where the party stands in the arena. ✅ |
| `Reward`, `RewardRandom` | 55 and 14 | First-clear materia and the repeat-clear pools, using the game's own weighted draw. ✅ every first clear; repeat draws seen on courses 1, 2 and 8 |
| `StoryFlag` | 23 | Clear flags, the Invitation, discovery, the Training Dummy display flag. ✅ |
| `BattleItemPossession` | `modJunon_Chapter11Roche_Drops` | Roche's Chapter 11 fight drops the Invitation. 🟡 |
| `BattleCharaSpec` | 929 | Two Roche variants carrying the drop, and 927 stat clones in six sets (`<spec>_JC02`, `_JC05`, `_JC07`, `_JC10`, `_JC11`, `_JC13`) carrying each course's HP factor and, from `_JC07`, Twisted weaknesses. ✅ |
| `EnemyTerritory`, `EnemyTerritoryLevel` | one pair per combined round | Combined rounds: two simulator rounds' enemy lists in one row. The build either rewrites spare simulator rows or adds new ones (`apply_course_design.py --combined-mode`). ✅ |
| `Hub`, `MapIconInfo` | 1 each | The Junon Colosseum fast-travel destination. ✅ |
| `Action`, `ActionGroup`, `PlannerEvent`, `StateChange`, `StateTrigger` and their resident and Junon copies | about 80 | The guards' new choice, the entry fade and jump, the arrival grant of the Invitation. ✅ |
| `BulletinBoard` | `oblMod_JunonColosseum_Noticeboard` | The course board. ✅ |
| `Object`, `ResidentObject`, `ObjectEntryAttributeList` | 1 each | A resident flow object for the guard sequence. ✅ |
| `Field/1350-JNONT/ObjectEnemyTerritory`, `StateChange` | 1 and 2 | Keeps a story-only enemy group out of the post-game arena. ✅ |

### Added in memory: `Item`

The Invitation, `key_Mod_JunonColosseumInvitation` (index 3902, with the Birdhouse Locations memo's look), is not in the
archive since 1.2.7, so another mod's `Item` table stays whole. The build writes the row from `data/memory-rows.json` to
`junon-rows.bin`, and the helper adds it to the loaded table (`native/src/memory_rows.hpp`, `table_rows.hpp`, from our
OG Enemy Skill mod): a new memory block with every row the table has, then ours.

It has to happen early. At start-up the game registers its core tables once and builds its own lists from them,
including the map from an item's number to its row, which saves and scripts use. A row added later is missing there. So
the helper points the game's five calls to that routine at itself when UE4SS loads the DLL, 20 seconds or more before
it runs, adds the row, then calls on. The routine itself stays as it is, because OG Enemy Skill finds it by its bytes. If it can't, the mod says so in a window (code JC-ROWS) and in `UE4SS.log`. ✅

The archive also carries Training Dummy's rows in the five tables both mods replace (`Colosseum`,
`ColosseumPositionData`, `EnemyTerritory`, `EnemyTerritoryLevel`, `EnemyParameter`). It holds 32 paths in all,
five of them new packages: the copied arena level pair, staged under both Junon map folders, and the
backdrop texture.

New rows are clones of existing rows with chosen fields changed. The builder, our DataObject reader and writer, checks
that every vanilla row is unchanged and every new row is reachable through the table's hash buckets.

## Getting in

- **The gate** (`gate.lua`). The colosseum opens on saves at chapter progress 12000 or more (Chapter 12). Saves past
  11805 (after Roche's Chapter 11 fight) or with chapter select unlocked count as having beaten Roche. Earlier
  chapters, including chapter replays, keep the story as it was. ✅
- **The Invitation.** Roche's two Chapter 11 specs (both phases) drop it. 🟡 not yet seen in play. On a save already past
  that fight without one, the first gate guard's idle state turns into a grant when the player arrives, with the
  game's own "Obtained" message. ✅ (seen in Key Items; the message itself not yet) Chapter 4's Roche uses other specs and never drops it.
- **The guards.** Both Shinra guards at the Junon Checkpoint get a new choice, *Show Colosseum Invitation*, through
  cloned Action rows. It fades to black and moves the player to the foyer. ✅
- **Fast travel.** A new Hub and map icon at an existing anchor point. The first entry earns it, and only once the
  player has landed and settled within 3 m of the arrival point (`flow.lua`). ✅
- **The board** (`foyer.lua`). A full-size quest board replaces a redundant lever to the right of the foyer door, with
  a Check point on its face. After a save made in the foyer the board's mesh isn't loaded yet, so the native helper
  loads it. ✅

## The arena

The game's colosseum fights need a *battle plan* level: a territory actor, spawn points and cameras. Junon's arena has
none for colosseum use, so the archive carries a copy of the prison colosseum's plan pair, moved to the Junon arena:

- `2360-UNDRS_BattlePlan_Resident`, copied as `1300-JUNOA_BattlePlan_ModJunonColosseum`, with its public World identity
  re-keyed and exactly 20 world positions moved (`tools/DataBuilder/BattlePlanPack.cs`).
- Its `_ServerBuild` partner, which holds the enemy spawn lists. Without it, no enemy can spawn.

`battle_plan.lua` asks the native helper to stream these levels (and Junon town's battle navigation) after the world
has finished streaming, and keeps them loaded while a course is in progress.

Three fixes make battles start there, all in the helper or Lua:

| Problem | Fix |
| --- | --- |
| The game never marks a level a mod streamed as *Ready* for battle, so every round waited on "Get Ready" | `ArenaReady` links the territory to its ServerBuild actor with the game's own weak-pointer setter, once per round ✅ |
| Three Mu rounds use fixed pop points that exist only in the simulator | `ArenaReady` clears `UsePopTargetPoint` on those rows during our courses and restores it 3 s after ✅ |
| Gold Saucer-sized spawn offsets (up to 26 m) put enemies outside Junon's 20 m ring | `foyer.lua` scales every spawn list to 12 m; `leash.lua` returns an enemy that stays outside the ring ✅ |

## Courses and rounds

- **Round pools.** `tools/make_round_pools.py` builds the pools from the game's own end-game rounds: the Gold
  Saucer's Musclehead courses, Chadley's Brutal and Legendary challenges and the regional legendary fiends. Summons,
  Sephiroth and simulator-staged rounds are left out. A round's weight is its enemies' total HP in our arena: each
  enemy's spec HP times the game's level factor (`EnemyParameter`) at its listed level or 67, whichever is higher;
  wave enemies don't count. Normal slots (1, 2, 4, 5, 7 and 8) hold 8 rounds and boss slots (3, 6 and 9) hold 10.
  Medians rise slot by slot and course by course, every boss slot sits above its neighbours, and no normal slot holds
  a round above the next boss slot's median. Rounds with two bosses are drawn only by course 14's encore. The pools
  use 109 different rounds.
- **Combined rounds.** Some rounds combine two fights into one: one `EnemyTerritory` row holds both rounds' enemy
  lists, and the first round's level row its settings (`tools/make_combined_rounds.py`). A pair has at most 6
  enemies, 5 distinct specs with none shared, 1 large enemy, 2 flyers and one half that calls waves, and never mixes
  level-synced fiends with fixed levels. A pair aims at 1.5 times its slot's median HP and never exceeds the next
  boss slot's median; a boss slot pairs its boss with a few adds, never a second boss. Combined rounds make up about
  a quarter of a slot's pool (`course-design.json` `combined.share`), after its single rounds. Their territory names
  look like any simulator round's, so the draw, the helper and the rank rules handle them unchanged. ✅
- **Rising enemy health.** Each course has a hidden HP factor (`hp_factor` in `course-design.json`): 1 on course 1,
  1.25 on courses 2 to 4, 1.5 on 5 and 6, 1.75 on 7 to 9, 2 on 10, 2.25 on 11 and 12, and 2.5 on 13 and 14. With
  it, a course's median total enemy health rises from about 0.52 million on course 1 to about 2 million on course 14.
  The game's hardest Legendary challenges, "Bonds of Friendship" and "To Be a Hero", total about 1.25 and 1.2
  million at level 70. The factor is carried by the `_JCnn` spec clones, which courses share in steps of 0.25. No
  rank rule names it.
- **Draws.** The Lua draws all 14 courses at start-up and after every course, and writes them to
  `junon-rounds.req`. The native helper (`RoundShuffle`) finds each course's round list in the loaded `Colosseum`
  table by its contents and overwrites it. Every course ships a unique list so they can't be confused. ✅
- **Round cap.** The game allows at most 10 rounds per course.
- **Two teams.** Courses use the game's two-team mode: pick six, teams of three alternate. A course ends on the result
  screen, not when a field pawn reappears, since the waiting team's leader is a field pawn between rounds. ✅
- **Music.** Every course uses the same per-round battle music list.

## Rank rules

Rules are cumulative and implemented in `buffwheel.lua`, from data in `buffwheel_data.lua`.

| Rule | How |
| --- | --- |
| Rivals | Each enemy gets one random status from the enemy boon list (Haste, Protect, Shell, Brave, Faith, Regen, Barrier, Manaward, Reflect, Critical up) 2 s after it appears, so its own set-up doesn't overwrite it ✅ |
| Rally | When the enemy count drops, every surviving enemy of the round gets one boon from the same list per fall, preferring one it doesn't have yet; an enemy not yet set up gets its boon when it is. The last enemy's fall rallies nobody ✅ (logged in play) |
| Course HP factor, Twisted weaknesses | `SetOverrideBattleCharaSpec` swaps each enemy, 2 s after it appears, to the course's cloned spec: HP times the course's factor, and from course 7 weaknesses turned to absorb ✅ |
| Riot rush, Bloodlust | Haste on enemies; Berserk on the party ✅ |
| Hall of mirrors | Reflect on enemies for the first 60 s of each round ✅ |
| Arms race | Each infusion taken adds one boon to a list every enemy gets for the rest of the course 🟡 |
| Time trap | Stop on one fighter every 30 fight seconds ✅ |
| Short rest | Records each fighter's HP and MP at the end of its round and caps the next start at that plus 20% HP and 15% MP, with `SetHPPercent` and `BPSetPlayerMP` ✅ (MP from logs; a spell after a cut took MP from the cut value) |
| Slim pickings | Two-infusion offers ✅ |
| Second wind | A once-a-second watcher: an enemy first seen below 20% HP is set to 50% once ✅ (courses 12 to 14 cleared with it) |
| Darkside | `BSC_Dark` at every round start; its 1.2 multipliers are the extra potency. Neither the status nor the Darkside materia charged HP in play, so `buffwheel.lua` does: every 200 ms of a Darkside round's fight, not while paused, it reads each fighter's `UEndBattleAPI.GetCurrentAbilityID`. A new reading in the cost set is one use and takes 5% of max HP with `SetHPPercent`, never below 1 HP. The cost set (`data/darkside-abilities.json`, 170 IDs in 114 families, from the vanilla `BattleAbility` table by `tools/extract_darkside_abilities.py`) holds the Abilities-command rows that spend ATB: weapon and folio abilities and the attacking command materia (Enemy Skill, Morph, Spare Change, Jump). Magic, items, limits, synergy, summons and utility commands are free. The Darkside materia at level 5, through the carrier accessory `E_ACC_7106`, brings the Darkside command; each use flips that fighter's cost off or on until the next round's start ✅ (build 0.9.25, checked in play by the owner) |
| Encore | Course 14's tenth round, two bosses ✅ |

## Mako infusions

- **The window.** `UEndMenuAPI.ShowMessageWindow` opens the game's own options window from Lua, in battle, with our
  text. Its pause flag doesn't stop a battle, so the Lua pauses the game with `SetGamePaused` while it is open. ✅
- **The offer.** About a second into each round. Each option draws a tier (common 60, rare 30, epic 10; after a boss
  round 20, 40, 40), then an infusion of that tier not taken or already offered. A refusal is allowed.
- **Statuses and specials** go on with `AddStatusChangeID`, again at every round start or whenever they lapse.
- **Accessory infusions** (`InfusionSkills` in the helper). The Lua writes the run's picks to `junon-infusions.req`.
  The helper adds each accessory's skill rows to every party member's equipment-skill map under our own key, with the
  game's own row function, and runs the game's parameter rebuild between rounds. A materia earring's spells appeared in
  a fighter's Spells list. ✅ Most other accessory effects aren't visible in our logs and haven't been checked one by
  one. 🟡
- **Materia carriers.** The game has earrings for only some materia. For the others the helper copies the row
  of the HP Up Materia Earrings in memory and names another materia: `E_ACC_8nnn` for `M_IND_nnn`, `E_ACC_7nnn` for
  `M_COM_nnn` (`native/src/materia_carrier.hpp`). Vanilla has no rows in those ranges. The `Equipment` table stays the
  game's, or another mod's; up to 1.2.6 the archive replaced it. ✅
- Nothing is saved. A course starts with no infusions and its end removes them all.

## Rewards and branding

- Rewards are `Reward` rows with materia at its `LvMax`, and `RewardRandom` pools for repeat clears. The board names the
  first-clear reward; each course text lists the repeat-clear materia.
- `branding.lua` re-themes the game's colosseum menu (`VR_Top_C`, theme 3) and result screen (`VR_Result_C`): our
  title, colours and an arena backdrop. The backdrop is a texture package cloned from the Gold Saucer's with new
  pixels (`TexturePack.cs`). Menus are branded from hooks on their own set-up calls so the old look doesn't flash. ✅

## The native helper

UE4SS 3.0.1 can't safely make some of the calls this mod needs from Lua, so a C++ helper makes them. Lua and the
helper talk through small files in the mod folder and through *markers*: transient actors whose names carry a request.

- **Thread safety.** This game calls ProcessEvent from task-graph worker threads, and UE4SS runs our Lua ticks and
  ProcessEvent callbacks on whichever thread calls next. A level load from a worker crashed the game. The helper
  checks the loader's per-thread state and serves engine work only on the game thread, at a safe point: the
  ProcessEvent of a Blueprint tick or a camera update, one unit of work per frame, and only while the package loader
  is idle. ✅
- **Finding the game's code.** The helper holds no addresses. At start-up it finds the package loader, the arena code
  and the infusion code by name and short code patterns through the [address map](https://github.com/CaitGPT/FFVII-Rebirth-Address-Map)
  library (`native/third_party/rebirth_addr`), and checks that each function has the shape it expects. When something
  is not found it switches that feature off and says why in its acknowledgement file. An offline test
  (`Build-NativeIdentity.ps1 -TestGameExe`) runs the same search on game exe files; it passes on the six Steam builds
  and Epic 1.005.
- **Level loads.** `LevelStreamingDynamic.LoadLevelInstance` through reflection, with its parameters read from the
  function's reflected layout. A Lua call fails in UE4SS 3.0.1 because of its `bool` out-parameter.

## Release package

`experiments/junon-foyer/Build-Release.ps1` runs the full archive build (`Build-Foyer.ps1`), then lays out
`End/Content/Paks/~mods/` and `End/Binaries/Win64/ue4ss/Mods/JunonColosseum/`. It leaves out development-only files
(`devtools.lua`, `dev.txt`), refuses machine paths in the scripts or a telemetry path in the helper, and writes the
zip, `SHA256SUMS.txt` and `release-manifest.json`.

The archive build stages every raw package, registers the new ones in the game's container header, packs with the
FF7R build of retoc, prepends the 16-byte prefix the game expects (shifting every block offset), then verifies and
unpacks the result and compares every chunk. Without a `dev.txt` the mod writes no telemetry and reads no test
switches.

## What was tested

- All 14 courses cleared in the game, on builds 0.9.17 to 0.9.20, with a development boost: fighters that couldn't
  fall and enemies that started at 30% HP and drained. First-clear rewards arrived on every course; repeat-clear draws
  were seen on courses 1, 2 and 8.
- Combined rounds (build 0.9.22, boosted): course 1's first three rounds forced to combined rounds; both groups were
  in the arena at once (the logs counted 6, 3 and 3 enemies, as expected).
- Combined rounds as new rows (build 0.9.24, boosted): course 2 played unforced, drawing one combined round, and
  course 1 with three forced combined rounds (6, 3 and 3 enemies); each round ended only when both groups were down,
  with no hang.
- Darkside's HP cost (build 0.9.25): the mod's charge, checked in play by the owner.
- Rally and the course HP factor (build 0.9.23, boosted): course 3 cleared, its first round a combined round with 6
  enemies, with one boon per survivor logged at each fall.
- Every enemy category in the game's 387 simulator rounds spawned in the arena in a survey, including Mu, Titan, Odin
  and Gilgamesh.
- Eight clean loads into the foyer in a row after the load-crash fix.
- Most later testing ran on a game install with Training Dummy 1.2.0, Battle Meters 1.1.0 and Biome Randomizer 1.1.0
  installed and enabled beside this mod.

Not yet checked in the game: Roche's Chapter 11 drop, the arrival grant, a Chapter 4 visit to the checkpoint, the
size of Darkside's extra potency, Turbulent Spirit's 60 s, most accessory effects, and unboosted balance beyond
course 1.

## Another archive over our tables

An archive that replaces the same tables and loads after ours (a higher number before `_P`) hides our rows. Live
2026-11-28 and 29, Simulator Upgrade's standard archive did that: the board went straight to a black "Get Ready" and
the game stopped, out of memory or on a bad read, with only game code on the stack. Its
`SimulatorUpgrade_JunonCompat_9200_P` version is built on our tables and keeps the courses. The helper's round shuffle
already finds each course's round list in the loaded `Colosseum` table; `compat.lua` reads its answer (`lists=0` in
`junon-rounds.ack`), and then `foyer.lua` withholds the board's Check point and shows the reason once a session. 🟡

## Performance

Measured 2026-12-07 on the Epic 1.005 test rig with a release-shaped install (the release zip only, no `dev.txt`),
the harness and UE4SS's fix, from a save at the foyer noticeboard. 1.2.4 against 1.2.5, the same scenes:

| Scene | 1.2.4 | 1.2.5 |
| --- | --- | --- |
| Foyer arrival, 90 s | 29.9 fps; stalls over 50/100/250 ms 13.3/2.0/0.7 a minute; 20.9 ms/s | 29.8 fps; 7.3/0.7/0.7 a minute; 16.4 ms/s |
| Colosseum menu opened 3 times, 60 s | 26.0 fps; 47/16/0 a minute; 77.4 ms/s | 29.0 fps; 4/3/0 a minute; 10.5 ms/s |
| A load into the foyer, 150 s | 35.8 fps; 10.8/5.2/2.4 a minute; 37.2 ms/s | 29.6 fps; 15.6/3.6/1.2 a minute; 29.3 ms/s |

The load windows are not a fair pair: 1.2.5's was a second try after the harness failed to read the load list, and the
harness's own work took more of it. The searches that are left, as the game log timed them:

- Finding the arena's levels in the world's list: 3-20 ms each (about 300 levels), a few times on arrival.
- The colosseum menu's rows: one search per opening, 143-263 ms.
- The old lever: up to three searches per visit (315 ms each); the arena's spawn points, up to three per load (two
  ran, 124-218 ms).
- The arena's characters in a course: one search at a round's start, when enemies arrive and when an infusion is
  picked (160-201 ms; four in a course-1 round, one per pick).

Our whole-game search check (`check_whole_game_searches.py`) finds none outside these
reasoned places.

## Text and languages

- The mod's own text follows the game's text language. `texts.lua` holds it and uses `game_lang.lua` (copied
  unchanged from FFVII-Modding's mod skill), which asks the game for a word only Japanese answers in Japanese. Only
  Japanese is translated; any other language shows English.
- Game words (statuses, accessories, materia, five Shinra ranks, the OK button) are read from the game's own text by
  key; our own Japanese is in `data/buffs.json` (`ja`, `name_key`, `name_ja`) and `data/course-design.json`
  (`title_ja`, `title_key`, `flavor_ja`, `repeat_clears_ja`, `approved_materia[].name_ja`), and the generators
  write it into `buffwheel_data.lua` as UTF-8.
- The archive's `Colosseum` tables hold English, and an archive holds one language. Rather than a second archive,
  `branding.lua` swaps the Japanese course names into the colosseum menu's rows (`OnCourseMenuSetupItem`) and the
  info panel's title and text (`OnCourseMenuSelectedIndexChanged`), as Simulator Upgrade does. Only text that is
  exactly ours is replaced. In English nothing is read or set.
- Infusion labels are cut to the window's 48 columns by width (a Japanese character is two), never in the middle
  of a character.
- Our other tables' words that the game shows itself. The guards' question and their "No." are the game's own
  Resident keys in `PlannerEvent` (`$CARDG_QST_06_0100_0100_00_vin` "Need something?", `$level_cmn_sel_no_iya` "No."),
  so every language has them; the pak's other tables are unchanged. "Show Colosseum Invitation", the leave prompt,
  the Invitation's name and description and the map name stay English in the tables, and `table_texts.lua` gives
  them Japanese on the game's own widgets as they are shown: the dialogue wheel (`EndMenuDirectionalSelector`),
  message windows and the area map's info window (from `branding.lua`'s hooks on every End menu's
  `AddToViewportEx`/`PlayAnimationEx`), and the item menu (`OnItemMenuSetupItem`, `OnItemMenuIndexChanged` and its
  `Detail` panel). No searches; only the widget a hook hands over is walked. The game's text tables are not
  replaced (other mods replace them too).
- Still English in Japanese: the native helper's Windows messages.

## Limits

- Rarely, the game stops on a black "Get Ready" or loading screen and never continues. We have seen it in the game's
  own Combat Simulator fights too, without our courses. Restarting the game recovers. The helper logs the package
  loader's state when a round's enemies don't appear.
- A course has at most 10 rounds.
- The helper is tied to UE4SS 3.0.1. Its code search works on any game build; the mod's data is for version 1.005.
- Infusions don't carry between courses, by design.
