# Missions and training: `DATA\Mission\*.wam`

How WA.exe 3.8.1 reads a mission or a training file, key by key, and what a
faithful reader must keep. `wh-assets` reads them with
`wh/assets/program/profile.hh` and `wh/assets/game_files/mission.hh`
(section 8).

- "The settings" are the match's settings block, the block `wh-sim` keeps
  ([../../design/setup.md](../../design/setup.md), section 4.4). A field is
  named as `SettingsBlock` names it (`wh/sim/state/settings_block.hh`).
- "Scheme byte 0xNN" is a byte of the scheme's body, counted from the start of
  the body, after `SCHM` and the version byte
  (`wh/assets/game_files/scheme.hh`).
- A number beside a message's name is its id in WA.exe's language table
  (`wh/assets/text/language_ids.hh`).
- The rules of the Windows profile reader in section 4 were measured by
  calling Windows on files made for the purpose.

## 1. Summary

- A `.wam` file is a Windows INI file. WA.exe has **no parser of its own**:
  every value is read with Windows' `GetPrivateProfileIntA` or
  `GetPrivateProfileStringA` on the file's path. The file is otherwise only
  opened once, to see that it exists, when the mission is chosen. So the
  format's real grammar is Windows': sections and keys case-insensitive, only
  the **first** section of a name is searched, the first key wins, values
  trimmed, a pair of quotes stripped, integers parsed with base prefixes
  `0x`, `0o`, `0b`, wrap-around and the first 255 characters (section 4).
- Paths: `Data\Mission\mission%d.wam` (missions 0..32, the menu slot) and
  `Data\Mission\training%d.wam` (1..9 basic training lessons, 11..16 the six
  training events); `Data` or `<cd>:\Data`.
- Sections WA reads: `[Mission]`, `[Teams]`, `[Options]`, `[HumanTeam]`,
  `[CPUTeam1]`..`[CPUTeam5]`, `[Enviroment]` (sic), `[Event0001]`..
  `[Event0300]`, `[Sequence0001]`..`[Sequence0300]`, `[Description]`. 230
  distinct key names (68 `Ammo_*`, 68 `Delay_*`, 17 + 18 option keys, 7
  team keys, 9 per-worm keys, 38 event keys, MissionNumber, TeamsInMission,
  WinningCondition, LandFile, Name). Section 5 lists every one with type,
  default, checks and destination.
- What the values become: `[Options]` keys go into the scheme on top of
  built-in scheme 4 (resource 285); others go straight into the match
  settings (wind, friction, seed, sudden death, turn rules, win condition);
  teams into the lobby's team records and the roster's worm records; ammo
  **adds** to the alliance's weapon stock; events and sequences become the
  match's two script queues (wh-sim's "event queue" and "setup queue"),
  which a replay header also records.
- Mission text is not in the file: `[Description] Name` is an index into
  WA's string tables (title MISSION_NAME_n, briefing MISSION_DETAIL_n,
  thumbnail `thumb<n>.bmp`) and also picks the **map picture**
  (`Data\Image\<name>.img` from a 33-entry table, or
  `Data\Mission\mission<n>.img` / `training<n>.img`). `Text_String_Index`
  picks EVENTTEXT_n; team and worm names are TEAMNAME_n / WORMNAME_n. There
  is no landscape seed or generator in the file; `LandFile` is only a string
  that must not be `none`.
- 14 language messages are WA's errors (MISSION_FILE_NOT_FOUND 680 ..
  MISSION_TOO_MANY_SEQ_EVENTS 693); section 6 gives the order and a named
  error for each. Nothing in this path writes out of bounds: every buffer is
  sized and every table index is range-checked (section 6.3).
- The game's own files (section 7): 48 files (33 missions, 15 training), all
  load without an error. They hold repeated sections and keys, misnumbered
  sections, misspelt keys and keys WA.exe never asks for, all of which the
  profile rules pass over in silence. A reader must do the same.

## 2. Choosing a mission

- The data folder is `Data` when the game runs from its own folder, else
  `<drive>:\Data` on the CD.
- A mission's file is `<data>\Mission\mission%d.wam` and a training file
  `<data>\Mission\training%d.wam`, with no range check on the number.
- Choosing a mission keeps its index and the team's failed attempts at it,
  and shows MISSION_FILE_NOT_FOUND (680) when the file does not open.
  Choosing a training file keeps its index, counts the failed attempts as
  999999, and shows TRAINING_FILE_NOT_FOUND (691) when it does not open.
  Choosing either clears the other.
- With neither chosen, the loading shows MISSION_NOT_SET (681) and fails.
- The loading runs right after the logic version is set to 500, both from
  the mission screen and from the training screen.
- The map descriptor is set after the loading (5.9).

## 3. Where the files come from

- Missions: the mission screen's slot (0..32) is the file number:
  `mission0.wam` .. `mission32.wam` (the game's files mix `Mission` and
  `mission`; Windows file names are case-insensitive, so a reader on another
  system must match them so too). The file's own `[Description] Name` (1..33
  in the game's files, a permutation) is the mission's identity: title,
  briefing, thumbnail and picture all use Name, not the file number.
  `[Mission] MissionNumber` is not used for anything (5.1).
- Training: event 0 (basic training) walks the lessons from 1, 4 or 7 (by
  the team's progress in it) while the lesson is below 10:
  `training1..9.wam`; events 1..6 load `training(event + 10).wam` = 11..16.
  `training10.wam` is never asked for (and does not exist).
- The front end reads `[Description] Name` before the match (title, detail,
  thumbnail), the loading reads everything else at launch, and setting the
  map descriptor reads Name once more. Each read is a fresh Windows call on
  the file.

## 4. The parser: Windows' profile reader

Every rule below was measured by calling `GetPrivateProfileIntA` /
`GetPrivateProfileStringA` on files made for the purpose (109 cases), and the
rules were then compared with Windows on **every read of every mission file
of the game** and on 400 random changes of each (inserted blanks, quotes,
CR/LF, `;`, `[`, `=`, NUL, 0x80/0xA0 bytes, repeated lines, case flips,
random bytes, odd values): 711,483 comparisons, no difference.

Lines and structure:
- Every CR and every LF ends a line (CRLF, lone CR, lone LF all work; a CR in
  the middle of a value cuts it). NUL and Ctrl-Z are ordinary bytes (no end
  of file). No line-length limit was found (70,000-byte lines work).
- Leading bytes 0x00..0x20 of a line are skipped (0xA0 is not). An empty line
  is ignored.
- A line starting with `;` is a comment. `#` is not a comment marker
  (`#K=12` is the key `#K`). An inline `; comment` is part of the value.
- A line starting with `[` is a section header: the name is the text up to
  the first `]` (or the end of the line if there is none), blanks trimmed both
  sides, inner blanks kept (`[ S  T ]` is `S  T`), anything after `]` ignored
  (`[S]K=12` defines no key). `[[S]]` is the section `[S`.
- Any other line containing `=` is a key: the name is the text before the
  first `=` with trailing blanks trimmed, the value the text after it with
  blanks (bytes <= 0x20, including NUL) trimmed both sides. `K==12` has the
  value `=12`. A line without `=` is ignored and does **not** hide a later
  key of that name.
- Keys before the first section belong to no section.
- A UTF-8 BOM is not understood: it makes the first line an ordinary line, so
  the first section disappears. A UTF-16 file (BOM FF FE, and also a
  BOM-less UTF-16 file measured once) is read as Unicode by Windows;
  `wh-assets` refuses a file that starts FF FE (`UTF16_TEXT`).

Lookup:
- Section and key names compare case-insensitively for ASCII only (`[\xC4]`
  does not match `\xE4`); the names WA passes are trimmed too.
- **Only the first section with a given name is searched**: `[S] J=1` then
  `[S] K=2` -> K is missing. This holds for duplicates that differ in case or
  blanks (`[s]`, `[ S]`).
- In that section the first key with the name wins, including a key with an
  empty value (`K=` then `K=5` reads as missing/empty).

GetPrivateProfileStringA(section, key, default, buffer, size):
- Missing section or key: the default with its trailing blanks removed
  (`"  dd  "` -> `"  dd"`).
- Found: the trimmed value; if it is at least 2 characters long and starts
  and ends with the same quote (`"` or `'`), both are removed (`" abc "` ->
  ` abc `, `"a"bc"` -> `a"bc`, `'abc"` unchanged, `""` -> empty).
- Then at most `size - 1` bytes plus a NUL (embedded NULs are copied).
  An empty value gives an empty string, not the default.

GetPrivateProfileIntA(section, key, default):
- The string as above with a 256-byte buffer (only the first 255 characters
  count: a 300-digit value parses its first 255 digits). Missing key, empty
  value, or a value that is empty after quote removal (`""`): the default.
- Otherwise Windows' integer parsing in base 0: skip bytes whose **signed**
  value is <= 0x20 (so 0x00..0x20 and 0x80..0xFF), one optional `+` or `-`,
  then `0x` -> base 16, `0o` -> base 8, `0b` -> base 2 (lower case only:
  `0X10` is 0), else base 10 (`010` is 10); digits until the first invalid
  character; arithmetic wraps modulo 2^32 (`4294967296` is 0,
  `-2147483649` is 2147483647); no digits -> 0 (`abc`, `-`, `- 5`, `+-5`).
- The result is unsigned; WA.exe then compares it signed or unsigned per
  key (section 5 gives each).

## 5. Every key WA reads, in its order

"u" = unsigned compare, "s" = signed. "Stored" is the width WA keeps. A
"team record" is the lobby's record of a team. A "roster worm" is a worm's
record in the match's roster: the human team is roster team 0, CPUTeam t is
roster team t. An "alliance's stock" is its weapon table in the settings,
an ammo count and a delay for each weapon kind.

### 5.1 The header checks

| Section | Key | Default | Check | Effect |
|---|---|---|---|---|
| Mission | MissionNumber | -1 | `== -1` -> 682 MISSION_NUMBER_MISMATCH | Nothing else: the value is never stored. Absent or `-1` both fail. |
| Teams | TeamsInMission | 1 | s: `< 2` -> read WinningCondition (u `< 4` and `== 0`) -> 683; read it **again** (u `< 4` and `== 2`) -> 683. s: `> 6` -> 684 MISSION_TOO_MANY_TEAMS | Number of teams including the human team. CPU teams read: `CPUTeam1 .. CPUTeam(TeamsInMission-1)`. 0 or negative passes when WinningCondition is 1, 3 or out of 0..3 (then no CPU team). |

### 5.2 `[Options]` -> the scheme

First built-in scheme 4 (resource 285, a v1 scheme: every weapon ammo 0 and
crate 0, power 2 except Ninja Rope, Parachute, Bungee and Teleport (0);
slots 39..44 and the super weapons zeroed by the loader). Then, in this
order, `GetPrivateProfileIntA("Options", key, default)` and the **low byte**
is stored (no range checks):

| Key | Default | Scheme byte | Meaning |
|---|---|---|---|
| FallDamage | 0 | 0x05 | fall damage (overridden again by 5.4) |
| DisplayRoundTime | 0 | 0x03 | display total round time |
| EnableActionReplay | 0 | 0x04 | automatic replays |
| LandRetreatTime | 3 | 0x01 | retreat time (s) |
| RopeRetreatTime | 5 | 0x02 | rope retreat time (s) |
| RoundTime | 30 | 0x17 | round time, s8: minutes, negative = seconds |
| TurnTime | 45 | 0x16 | turn time, s8 |
| MineFuse | 3 | 0x12 | mine delay (4 = random) |
| ObjectType | 0 | 0x11 | hazardous objects |
| WeaponCrateDrops | 0 | 0x0C | weapon crate probability |
| HealthCrateDrops | 0 | 0x0E | health crate probability |
| UtilityCrateDrops | 0 | 0x10 | utility crate probability |
| HealthCrateEnergy | 15 | 0x0F | health crate energy |
| EnableSecretWeapons | 1 | 0x23 | super weapons (`super_weapons_available` is forced to 1 anyway, 5.4) |
| SuddenDeathType | 0 | 0x0A | sudden death event 0..3 |
| PauseBetweenTurns | 10 | 0x00 | hot-seat delay (s) |
| WormSelect | 0 | 0x09 | worm select |

Then scheme byte 0x85 is set to 4 (weapon slot 24, Ninja Rope, power 4).
The match setup later expands the scheme into the settings; that expansion
is its work.

### 5.3 Teams

`[HumanTeam] NumberOfWorms` (default 1) is stored as a byte, the human
team's worm count. The byte, read signed, minus 1 must be at most 7
(unsigned), else 686 MISSION_BAD_HUMAN_WORMCOUNT. Only the low byte counts:
257 passes as 1, -255 as 1. Nothing else of the human team's record comes
from the file (it is the player's own team).

For each CPU team t = 1 .. TeamsInMission-1, section `CPUTeam%d`, into team
record t:

| Key | Default | Check | Stored |
|---|---|---|---|
| TeamSkill | 50 | u `> 100` -> 687 MISSION_INVALID_SKILL (negative fails too) | the record's player byte = `(s8)-skill` (CPU level by `(19 - player)/20`; 0 means player 0). Also picks the generated flag `cpuflag<level>.bww`. |
| AlliedGroup | 1 | low byte u `>= 6` -> 688 MISSION_INVALID_COLOUR | the team's colour (its alliance); also the alliance of this team's ammo (5.7) |
| (fixed) | | | rounds won = 0 |
| SoundBank | the language's speech bank (`English` outside language ids 2..49) | `GetPrivateProfileStringA`, 65-byte buffer | the speech bank folder name, up to 64 characters |
| (fixed) | | | the fanfare `scifisynth.wav`, with the bank and the fanfare both in the data folder |
| NumberOfWorms | 1 | low byte, read signed, minus 1 above 7 (u) -> 689 MISSION_INVALID_WORMCOUNT | the worm count |
| (fixed) | | | handicap 0, no slot in the team store, active |
| MissionVital | 0 | | `value != 0`; becomes the roster team's flag, wh-sim's `passive` ("its alliance loses with it") |
| TeamNameNumber | 0 | u `< 11` -> TEAMNAME0..10 (467..477), else 467 | the team's name (a 17-byte field) |
| Worm%d_NameNumber, d = 1..NumberOfWorms | 0 | u `< 12` -> WORMNAME_0..11 (455..466), else 455 | worm d's name (17-byte fields) |

`Flag` and `GraveStone` are never read: the flag comes from TeamSkill, the
grave stays as the lobby left it (not verified). The lobby's team count goes
up by one for each CPU team.

Then the match setup builds the roster and the alliances' stocks from the
team records and the scheme, and `menu_without_draw`,
`menu_without_sudden_death` and `menu_without_wins` are set to 1 (not
decoded).

### 5.4 Straight into the settings

| Section | Key | Default | Stored | Notes |
|---|---|---|---|---|
| Options | FallDamage | 0 | `fall_damage`, byte | replaces the scheme's `v*50` expansion |
| Options | SuddenDeathWaterRise | 0 | `water_rise_per_turn`, byte | pixels, raw, not the scheme's `v*v*5` |
| Options | SuddenDeathWormDamage | 0 | `sudden_death_health_drop`, u16 | |
| Options | GirderRadius | 400 | `girder_reach`, u16 | |
| Enviroment | FixedWind | 0 | (kept as u16) | used only when Wind is negative |
| Enviroment | Wind | **state**: `fixed_wind ? -1 : (max_wind <= 127 (u16) ? max_wind : 100)` | low byte s8 `< 0`: `fixed_wind` = 1 and `max_wind` = FixedWind (u16); else `fixed_wind` = 0 and `max_wind` = (s16)(s8)Wind | Wind -1 with FixedWind -35 gives a fixed wind of 0xFFDD |
| Enviroment | Friction | **state**: `friction_percent` | `friction_percent` = low byte; `entity_friction` = `(byte << 16) / 100`, unsigned, rounded down; `friction_from_percent` = 1 | |
| Enviroment | IndestructableBorder | 0 | `indestructible_border`, byte | wh-assets' `roof_without_border` |
| Enviroment | IndestructableLandscape | 0 | `indestructible_terrain`, byte | indestructible land |
| Enviroment | LogicRandomSeed | **state**: `match_seed` | `match_seed`, 32 bits | absent = whatever the setup put there |
| Enviroment | AlliedGroupToGoFirst | 0 | `first_alliance`, byte | |
| Enviroment | Sound | -1 | 0: no music; else the playlist below | first music track (1..11 in `<data>\streams`, whose path the settings keep); -1 = all random; no range check |
| Mission | WinningCondition | 0 | u `>= 4` -> -1; the settings keep the value, and `win_condition` = 3 for 1 and 3, else 2 | wh-sim's `win_condition` (2 and 3 the missions' rules) |
| Options | WeaponsDontEndTurn | 0 | `shots_keep_turn`, byte | |
| Options | LossOfControlDoesntEndTurn | 0 | `hurt_keeps_turn`, byte | |
| Options | TurnEndFinishesGame | 0 | `round_ends_with_turn`, byte | |
| Options | JetPackTimeLimit | 20 | a byte of the settings | not decoded |
| Options | Sheep | 0 | `drop_excludes_super_sheep`, byte | sheep heaven |
| Options | Score | 0 | `hud_lowered`, byte | not decoded for missions |
| (fixed) | | | `super_weapons_available` = 1 | super weapons always on |
| Options | PauseTimerWhileFiring | 1 | `timer_waits_for_worm`, byte | |

The music playlist: unless Sound is -1, it is the first track; the other of
the 16 tracks are drawn with the game's `rand() % 11 + 1`. The
playlist's length is 16 and a byte beside it is set to 75 (not decoded);
with music off in the options the length is 0.

Afterwards the opening team of each active alliance
(`alliance_opening_team`) is zeroed: match setup. "state" defaults mean the
value WA holds from the built-in scheme and the match setup;
`MissionOverrides` holds these three as optional values.

### 5.5 `[EventNNNN]`, `[SequenceNNNN]`

Section names are `Event%04d` / `Sequence%04d`: exactly 4 digits, numbers
1..300.

Events:
1. `[Event0001] EventEnd` (default 0) is read first; if nonzero there are no
   events at all and **Event0001 itself is not loaded**.
2. For n = 1..300: section `Event%04d` (n):
   - `Retries` (0), s: `> attempts` -> the section is skipped (but step 3
     still runs). The attempts are the team's failure count for this
     mission (0..127, kept in the team file), 999999 for training. So
     `Retries=k` means "from the k-th failure on" (hints).
   - else if 128 entries are already queued -> 692
     MISSION_TOO_MANY_TURN_EVENTS. This test comes **before** the type is
     known, and absent sections pass the Retries test, so once 128 entries
     are queued any later section number before the EventEnd fails.
   - `Turn` (0) is the entry's first field; `TypeOfEvent` (0) gives the
     code by the table below when u `< 19`, else 0, the second field. Codes
     1..14 read the payload below and are queued; any other code (0, 15,
     16, 17, 19) is not queued.
3. `EventEnd` (0) of the same section: nonzero stops. Missing everywhere:
   the loop ends after Event0300.

Sequences: the same, with `[Sequence0001] EventEnd` read first, **no `Turn`
key**, 693 MISSION_TOO_MANY_SEQ_EVENTS, and codes 1..7, 15, 16, 17 queued;
8..14 and 19 not.

TypeOfEvent -> code, and what the match does with it:

| TypeOfEvent | Code | What the match does | `EventCode` | Queue |
|---|---|---|---|---|
| 0 | 0 | | NONE | neither |
| 1 | 3 | places a weapon crate | PLACE_WEAPON_CRATE | both |
| 2 | 4 | places a health crate | PLACE_HEALTH_CRATE | both |
| 3 | 5 | places a target (crate type 3) | PLACE_TARGET | both |
| 4 | 8 | the Nuclear Test's effects: messages WATER_RISE (the weapon's rise, 8 seconds), FLASH (8 seconds) and POISONED (the weapon's poison, bit 2, or bit 8 from logic version 168), and sound 7 | UNKNOWN_8 | events |
| 5 | 9 | message EARTHQUAKE (8 seconds, no team) | UNKNOWN_9 | events |
| 6 | 10 | message RAIN (100 Armageddon meteors, one every 166 ms), the camera to the map's centre | UNKNOWN_10 | events |
| 7 | 11 | message SUDDEN_DEATH | UNKNOWN_11 | events |
| 8 | 15 | waits until no marked crate (weapon or health) is on the map | UNKNOWN_15 | sequences |
| 9 | 16 | waits until no marked target is on the map | UNKNOWN_16 | sequences |
| 10 | 7 | shows the text on the message board, held three times as long as the match's own lines | SHOW_TEXT | both |
| 11 | 19 | nothing | UNKNOWN_19 | neither |
| 12 | 14 | jumps to a turn (turn = arg - 1, rescan) | JUMP_TO_TURN | events |
| 13 | 1 | places a mine | PLACE_MINE | both |
| 14 | 2 | places an oil drum | PLACE_DRUM | both |
| 15 | 17 | starts the sequence again | RESTART_SEQUENCE | sequences |
| 16 | 6 | ends the round: the game state becomes 5, and neither queue runs again | END_ROUND | both |
| 17 | 12 | holds the sequence until CLEAR_FLAG | SET_FLAG | events |
| 18 | 13 | lets the sequence run again | CLEAR_FLAG | events |

Code 18 (WAIT_TURN, a sequence step: it waits until the turn count reaches its
first payload word) is unreachable from a file.

Payload keys (identical names in both queues). A replay's header carries
the records as the match keeps them. An event's record is 0x88 bytes,
with its payload after the turn and the code, at +0x08; a sequence step's
is 0x84 bytes, with its payload at +0x04. The offsets below are into
the payload:

| Code | Key | Default | Stored |
|---|---|---|---|
| 3 | PlaceWeapon_Bonus_Points | 0 | +0x00, 32 bits |
| 3 | PlaceWeapon_Bonus_TurnExtension | 0 | +0x04, 32 bits |
| 3 | PlaceWeapon_XPosition / YPosition | 0 | +0x08 / +0x0A u16 (the match reads them as s16; X < 0 = a random spawn point) |
| 3 | PlaceWeapon_Contents | **1** | +0x0C, 32 bits: the weapon kind of the file's weapon number when u `< 69`, else 0 |
| 3 | PlaceWeapon_OnGround / Marked / Vital | 0 | +0x14 / +0x18 / +0x1C, 32 bits, `value != 0` |
| 3 | PlaceWeapon_Ammo | **1** | +0x10, 32 bits, raw |
| 4 | PlaceHealth_Bonus_Points / _Bonus_TurnExtension | 0 | +0x00 / +0x04 |
| 4 | PlaceHealth_XPosition / YPosition | 0 | +0x08 / +0x0A u16 |
| 4 | PlaceHealth_Health | **15** | +0x0C, 32 bits |
| 4 | PlaceHealth_OnGround / Marked / Vital | 0 | +0x10 / +0x14 / +0x18, `!= 0` |
| 5 | PlaceTarget_Bonus_Points / _Bonus_TurnExtension | 0 | +0x00 / +0x04 |
| 5 | PlaceTarget_XPosition / YPosition | 0 | +0x08 / +0x0A u16 |
| 5 | PlaceTarget_TargetType | 0 | +0x0C = v when u `< 2`, else 0 |
| 5 | PlaceTarget_OnGround | 0 | +0x18, `!= 0` |
| 5 | PlaceTarget_FallSpeed | 0 | +0x10, 32 bits, raw |
| 5 | PlaceTarget_Marked / Vital | 0 | +0x1C / +0x20, `!= 0`; +0x14 = 0 |
| 1 / 2 | PlaceMine_* / PlaceDrum_* XPosition, YPosition | 0 | +0x00 / +0x02 u16 |
| 1 / 2 | PlaceMine_OnGround / PlaceDrum_OnGround | 0 | +0x04, 32 bits, **raw** (not 0/1; the placed object gets it as it is) |
| 7 | Text_String_Index | 0 | id = EVENTTEXT_v (544 + v) when u `< 117`, else 544 (EVENTTEXT_0) |
| 14 | SetEventTurn_TurnNumber | 0 | +0x00, 32 bits |

Text: an event keeps the first 127 characters of the string and a NUL:
**truncated to 127 characters**. A sequence step whose string is 128
characters or longer is **dropped** (not queued); a shorter string is copied
into the 128-byte payload. The string is the current language's, so this
depends on the language file, not on the `.wam`.

Order: entries are queued in section order and never sorted. The match
skips an entry whose Turn is below the current turn and stops at one above
it, so out-of-order Turns are not run in order (nine of the game's missions
have them).

When the match runs them (wh-sim's `manager/mission_script.cc`):

- Between turns, once the message board is empty and no worm waits to be
  placed, the match runs at most one event a frame, and that frame does
  nothing else. With no event to run, the sequence runs if its call is
  pending. During a turn the sequence runs every frame.
- The sequence runs step after step until one waits or cannot run, while
  SET_FLAG's flag is clear. A place the match picks (`XPosition` below 0)
  that it cannot find makes the entry wait; it is tried again later.
- Neither queue runs once the round's end is decided (any game state but
  0).
- A crate or a target with `OnGround` set is put on the ground below its
  place, as far as the water, and falls no further; without it a weapon or
  health crate drops and opens its parachute, and a target comes down on
  its parachute. `Marked` ones are counted while they are on the map (codes
  15 and 16 wait for the counts); a `Vital` one ends the round when it goes.
- A mine or a drum draws its fuse first when the scheme's placed-mine fuse
  is random, the drum too. A mine never turns out a dud.

### 5.6 LandFile

`GetPrivateProfileStringA("Enviroment", "LandFile", "none", buf, 48)`,
compared with `none` and its NUL (5 bytes): equal -> 690 MISSION_NO_LAND.
The compare is exact and case-sensitive: `None`, `NONE` and an empty value
(`LandFile=`) pass. The string (at most 47 characters) is copied into the
settings, the first 48 bytes of a 92-byte map block that also holds the map
descriptor. Nothing in the loading opens it; the landscape is the picture
(5.9).

### 5.7 Ammo and delays

The human team's keys first, into alliance 0, then for roster teams 1 ..
team_count-1 `CPUTeam%d`'s keys, into the alliance of the team's colour.
Keys are `Ammo_<Name>` and `Delay_<Name>` with these names and kinds (in
read order):

Bazooka 1, HomingMissile 2, Mortar 3, HomingPigeon 4, SheepLauncher 5,
Grenade 6, ClusterBomb 7, BananaBomb 8, MoleBomb 26, Shotgun 11, Handgun 12,
Uzi 13, Minigun 14, Longbow 15, FirePunch 16, DragonBall 17, Kamikaze 18,
Prod 20, Axe 9, Dynamite 21, Mine 22, Sheep 23, SuperSheep 24, AquaSheep 25,
EarthQuake 10, AirStrike 27, NapalmStrike 28, PostalStrike 29, MineStrike 30,
Armageddon 56, BlowTorch 32, PneumaticDrill 33, Girder 34, BaseballBat 35,
BridgeKit 36, Batrope 37 (Ninja Rope), Bungee 38, Parachute 39, Teleport 40,
Scales 41, SuperBananaBomb 42, HolyHandGrenade 43, SallyArmy 45, MBBomb 46,
FlameThrower 44, PetrolBomb 47, Skunk 48, MingVase 49, SheepStrike 50,
CarpetBomb 51, MadCow 52, OldWoman 53, MoleSquadron 31, Donkey 54,
NuclearBomb 55, SelectWorm 59, Freeze 60, MagicBullet 61, FastWalk 64,
LaserSight 65, DamageX2 67, Invisibility 66, LowGravity 63, CrateSpy 68,
SuicideBomber 19, DoubleTime 69, CrateShower 70, JetPack 62, and
**Armageddon 56 again**. The Delay list has the same names with
SuicideBomber moved after Kamikaze, and Armageddon twice as well. Kinds 57
(SKIP_GO) and 58 (SURRENDER) have no key.

- Ammo: the kind's u16 ammo count in the alliance's stock is unchanged when
  it is 0xFFFF (unlimited) or the value is 0; -1 makes it unlimited;
  anything else is **added** (16-bit wrap; -2 subtracts). Since built-in
  scheme 4 has 0 ammo everywhere, a value usually sets the count, but two
  CPU teams with the same AlliedGroup add up, a CPU team with AlliedGroup 0
  adds to the human team's stock, and `Ammo_Armageddon=n` gives 2n.
- Delay: the kind's u16 delay in the alliance's stock = value; a missing
  key writes 0, so the last team of an alliance decides every delay.
- Training only: kinds 57 and 58 of alliance 0 are set to 0 after the human
  team's keys.

### 5.8 Worms

For d = 1..NumberOfWorms, keys `Worm%d_<Key>` in the team's section, into
roster worm (team, d):

| Key | Default | Stored | Teams |
|---|---|---|---|
| Energy | 100 | health, u16 | both |
| DeseasePoints | 0 | poison, u16 | both |
| ArtileryMode | 0 | artillery mode, byte | both |
| PlaceWorm | 0 | placed by the file, byte | both |
| XPosition | 0 | x, 32 bits | both |
| YPosition | 0 | y, 32 bits | both |
| FixedWeapon | 0 | the weapon kind of the file's weapon number when u `< 69`, else 0 | CPU only |
| ActionRadius | 0 | action radius, u16 | CPU only |
| Vital | 0 | wh-sim's `must_survive`, byte | both |

CPU worms: PlaceWorm becomes 1 when X or Y is nonzero. Not for the human
team. The loop assumes the roster lists the human team then CPUTeam1, 2...
in order.

### 5.9 `[Description] Name`: text, thumbnail, picture

`GetPrivateProfileIntA("Description", "Name", 0)`; for training the index is
`Name + 33` (u32). `Difficulty` is never read.

- Title: index 48 -> 728 TRAINING_COMBO_ENTRIES_5_CD or 729 _STEAM (by
  whether the game runs from its own folder); u `>= 49` -> 790
  MISSION_NO_MISSION; else by a table: 0 -> 790, 1..33 ->
  MISSION_NAME_1..33 (478..510), 34..43 -> TRAINING_TEXT1..10 (760..769),
  44..47 -> TRAINING_COMBO_ENTRIES_1..4 (724..727). No mission selected:
  790. The string is then trimmed of spaces (presumably; not decoded).
- Briefing: u `>= 49` -> 790; else by a table: 0 -> 790, 1..33 ->
  MISSION_DETAIL_1..33 (511..543), 34..43 -> TRAINING_DESC1..10 (770..779),
  44..48 -> TRAINING_TRAIN_DETAILS_1..5 (733..737). Nothing selected: id 0
  (BLANK).
- Thumbnail: missions `graphics\missionmenu\thumb%d.bmp` with Name (signed
  `%d`, any value); training `thumb0.bmp`.
- Map picture: n = Name (mission) or -Name (training).
  - n in -16..-1: training picture -n: `Data\Image\<name>.img` for 11 Mars,
    12 Cars, 13 Horny, 14 Village, 15 NewYork, 16 Treasure, else
    `Data\Mission\training<-n>.img`.
  - n in 1..33: mission picture n: `Data\Image\<name>.img` for 1 Chateau,
    2 Books, 3 Flowers, 4 Chemist, 5 City, 7 Desert, 8 Dino, 9 Droids,
    10 Kermit, 11 Farmyard, 12 Fruity2, 13 Horny, 14 MadCows, 15 Mars,
    16 Wormore, 17 MPSLogo, 18 Rocky, 19 Paris, 20 Plumbing, 21 Snow,
    22 Pumpkins, 23 Woods, 24 Sub, 25 Shoes, 27 T17Space, 28 Toys,
    29 Mushroom, 30 Polar, 31 Train, else (6, 26, 32, 33)
    `Data\Mission\mission<n>.img`; 17 and 27 use `mission17/27.img` instead
    when the logic version is below 33 and the file exists (old replays).
  - Any other n: no picture (empty path). A training file with Name
    -1..-33 therefore shows a mission picture.
- The map descriptor is what a replay records: `map_descriptor_kind` = -3
  (mission) or -4 (training), `map_seed` a value the setup already holds,
  and `map_name` = Name. Reading the picture is `wh/assets/pictures/image.hh`'s.

### 5.10 Keys WA.exe never reads

The game's own files carry keys WA.exe never asks for: `[Mission]
WinningWeapon`, `[Description] Difficulty`, `[CPUTeam#] Flag` and
`GraveStone`, a round-extension bonus beside the two bonuses of 5.5, `Turn`
in a sequence, `[Events] TotalNumberOfEvents`, and `Text_String_Index` in a
section of another type. A misspelt key is never read either, and where it
stands for a text the event shows EVENTTEXT_0. Key names that differ only in
case work.

## 6. Quirks and bad input

### 6.1 Errors, in WA's order (first one wins)

| # | Condition | WA.exe's message (id) | `MissionError` |
|---|---|---|---|
| 0 | no mission/training selected | MISSION_NOT_SET (681) | caller (not a file property) |
| 0 | file cannot be opened | MISSION_FILE_NOT_FOUND (680) / TRAINING_FILE_NOT_FOUND (691) | caller (I/O) |
| 1 | MissionNumber missing or -1 | MISSION_NUMBER_MISMATCH (682) | `NUMBER_MISSING` |
| 2 | TeamsInMission < 2 (s) and WinningCondition 0 or 2 | MISSION_NOT_ENOUGH_TEAMS (683) | `NOT_ENOUGH_TEAMS` |
| 3 | TeamsInMission > 6 (s) | MISSION_TOO_MANY_TEAMS (684) | `TOO_MANY_TEAMS` |
| - | the built-in scheme failed to load | MISSION_INVALID_SCHEME (685) | unreachable |
| 4 | human NumberOfWorms low byte not 1..8 | MISSION_BAD_HUMAN_WORMCOUNT (686) | `BAD_HUMAN_WORM_COUNT` |
| 5 | CPU TeamSkill > 100 (u) | MISSION_INVALID_SKILL (687) | `INVALID_SKILL` (+ team) |
| 6 | CPU AlliedGroup low byte >= 6 | MISSION_INVALID_COLOUR (688) | `INVALID_ALLIANCE` (+ team) |
| 7 | CPU NumberOfWorms low byte not 1..8 | MISSION_INVALID_WORMCOUNT (689) | `INVALID_WORM_COUNT` (+ team) |
| 8 | a 129th included event | MISSION_TOO_MANY_TURN_EVENTS (692) | `TOO_MANY_EVENTS` (+ section) |
| 9 | a 129th included sequence step | MISSION_TOO_MANY_SEQ_EVENTS (693) | `TOO_MANY_SEQUENCE_STEPS` (+ section) |
| 10 | LandFile missing or exactly `none` | MISSION_NO_LAND (690) | `NO_LAND` |
| - | the file is UTF-16 | (WA reads it as Unicode) | `UTF16_TEXT` |

Per team checks are in team order (skill, colour, worm count of team 1, then
team 2...). Side effects WA has already made when it fails (team records,
scheme, the match setup for errors 8..10) are the caller's problem;
`read_mission` just returns the error.

### 6.2 Quirks a faithful reader must keep

- All of section 4: first section only, first key only, quotes, blanks,
  base prefixes, wrap-around, 255-character integer limit, `;` comments but
  not `#`, UTF-8 BOM hides the first section.
- Event0001 / Sequence0001 carrying `EventEnd` is not loaded itself; in any
  other section the entry is loaded before EventEnd is checked.
- A section is a candidate even when it does not exist (Retries 0 passes);
  only `EventEnd` ends the walk, else Event0300 / Sequence0300.
- The 128 limit counts before the type is known (6.1, #8).
- Retries is signed: a negative Retries is always included.
- Byte truncation: NumberOfWorms, AlliedGroup, and every option stored as a
  byte keep only the low 8 bits (WA validates the truncated value where it
  validates at all); u16 for X/Y in events, Energy, ActionRadius, delays.
- Ammo is additive per alliance; Armageddon counts twice; delays are
  overwritten (a missing key resets to 0).
- PlaceWorm forced to 1 for CPU worms with a position; not for the human.
- `PlaceMine_OnGround` / `PlaceDrum_OnGround` keep the raw value; the crate
  and target flags become 0/1.
- Defaults that are not 0: TeamsInMission 1, MissionNumber -1, TeamSkill 50,
  AlliedGroup 1, NumberOfWorms 1, Worm Energy 100, GirderRadius 400,
  JetPackTimeLimit 20, PauseTimerWhileFiring 1, Sound -1, LandRetreatTime 3,
  RopeRetreatTime 5, RoundTime 30, TurnTime 45, MineFuse 3,
  HealthCrateEnergy 15, EnableSecretWeapons 1, PauseBetweenTurns 10,
  PlaceWeapon_Contents 1, PlaceWeapon_Ammo 1, PlaceHealth_Health 15,
  LandFile "none", SoundBank (language bank); Wind, Friction and
  LogicRandomSeed default to the match state.
- WinningCondition outside 0..3 is stored as -1 and counts as 2.
- Name, Contents, FixedWeapon, TypeOfEvent, Text_String_Index,
  TeamNameNumber, Worm%d_NameNumber, TargetType, WinningCondition are all
  compared **unsigned**: negative values take the out-of-range branch.

### 6.3 Memory safety

Every write in this path is bounded: SoundBank (a 65-byte buffer), LandFile
(48, into a 48-byte field), event text (127 characters and a NUL into 128
bytes), sequence text (copied only when shorter than 128), queue counts
checked before each write (128 records each), team count <= 6 (5 CPU team
records), worm counts 1..8, alliance 0..5, every table index range-checked.
The only unbounded copies are the team's name and the worms' names from the
language file (17-byte fields): a **language file** with a team or worm name
of 17+ characters spills into the SoundBank / next worm name (the team
name is written after SoundBank). That is a property of the language file,
and a caller that resolves the names keeps them to 16 characters
(`TEAM_NAME_LIMIT`). No `.wam` content can make WA.exe write out of bounds.

## 7. The game's own files

`DATA\Mission` holds 48 `.wam` files: missions 0..32 and training 1..9 and
11..16. Every one is plain ASCII with CRLF line ends, and every one loads
without an error, at 0 failed attempts and at 127.

What a reader meets in them, and must take as WA.exe does:

- A section that comes twice. Only the first is read (section 4), so the
  second one's entry is lost; where the second holds the `EventEnd`, the walk
  goes on to section 0300.
- A key that comes twice, and a line without `=`.
- A section whose number does not have four digits, or that comes after the
  `EventEnd`. It is never read.
- Events whose `Turn` goes down from one section to the next (5.5).
- `MissionNumber` that is not the file's number. It is never used (5.1).
- `SoundBank` naming a bank that does not exist.
- A training file is `TeamsInMission=1` with `WinningCondition` 1 or 3.

No file of the game has an entry of a type its queue drops, and none sets
`SetEventTurn_TurnNumber`.

## 8. In wh-assets

- `wh/assets/program/profile.hh`: `Profile::parse` splits a file into sections
  and keys by the rules of section 4, and `get_string`, `get_int` and
  `parse_profile_integer` answer as Windows does. It serves any file WA.exe
  reads through `GetPrivateProfile*`.
- `wh/assets/game_files/mission.hh`: `read_mission` reads the keys of section
  5 in WA.exe's order and returns a `MissionFile`, or the first `MissionError`
  of 6.1. `event_code` is the table of 5.5, `apply_ammo` the rule of 5.7,
  `mission_scheme` the scheme of 5.2, and `mission_title`, `mission_briefing`,
  `mission_thumbnail_path` and `mission_picture` are 5.9. `event_text` and
  `drop_long_sequence_texts` are what WA.exe does once the language's strings
  are known.

A caller reads the file's bytes and resolves the language strings itself.
The tests are in `tests/assets/`, and the fuzz targets in `fuzz/assets/`.

## 9. A mission as a match and as a replay

`wh::match_setup::mission_request` (`wh/match_setup/mission_request.hh`)
builds a mission's or a training lesson's match from a `MissionFile`:

- the offline match first: built-in scheme 4 with the file's `[Options]`
  (5.2), the player's team in alliance 0 and the computer teams after it
  (5.3);
- then the settings the file writes straight in (5.4), the worms (5.8), the
  ammo and delays (5.7) and the two queues (5.5), each entry as the match
  keeps its record;
- the map is the lesson's or mission's picture (5.9), map descriptor kind -4
  for training and -3 for a mission, built as a map-library map with no
  spawn quota, a cavern when the settings have an indestructible border.

The match then sets up from that state alone, as its replay does: a
mission's replay header (kinds 2 and 3) carries the state in place of the
scheme's expansion, and `request_from_header` reads it back into the same
request. A recording of a lesson made here plays in WA.exe.

WA.exe does not record what its computer teams do: it builds its own AI for
each computer team as the turn starts and runs it again when the replay
plays. A recording whose computer teams another program played therefore
does not play back in WA.exe. The lessons have no computer teams.

## 10. After the match: what the team keeps

When a mission's or a training lesson's match ends, WA.exe's mission and
training screens judge the round and write the result into the team that
played it, in `User\Teams\WG.WGT` (`wh/assets/game_files/team.hh`).
`wh::game::count_mission` and `count_training`
(`wh/game/missions/lesson_results.hh`) do the same, and the app saves the
file after every counted result.

A mission is won (`mission_won`) only when its round ended: not while
playing or quit, not drawn, not at a fault, and with the player's team not
eliminated. Then its WinningCondition decides:

| WinningCondition | Won when |
|---|---|
| 0 | no team outside the player's alliance stands: a team stands while its worms have health left and it isn't eliminated |
| 1 | the game is over (end state 4) |
| 2 | a team of the player's alliance stands, and the game isn't over |
| 3 | the mission's script ended the round (end state 5) |
| anything else | never |

A lost mission, a quit one included, adds a failed attempt, up to 127. A
won one gives a medal unless the team already has gold: gold with no
failed attempts, silver after 1 to 3 if the team has less than silver,
bronze after more if it has none. The failed attempts go back to 0, and the
file's missions won becomes at least the mission's index plus 1. Winning
missions 3, 7, 12, 15, 19, 24 and 32 grants unlocks 3, 7, 4, 5, 6, 13 and
11. A mission reads its file at the team's failed attempts, so an event
whose Retries is at most that count joins the match (5.5).

Training counts nothing when the round is still playing, quit or drawn, or
the player's team is eliminated. Basic training (lessons 1 to 9) passes a
lesson only when its script ends the round. Its stage is the team's first
training medal byte: passing lesson 3 makes it 1, lesson 6 makes it 2, and
lesson 9 makes it 3 and grants unlock 0 (Blood). The events (lessons 11 to
16) keep the round's time in whole seconds when it is longer than the
team's best, and a new best gives the medal it reaches, by the same rule as
a mission's medal: never a worse one.

| Lesson | Gold | Silver | Bronze (seconds) | Unlock on gold |
|---|---|---|---|---|
| 11 | 210 | 150 | 90 | 10 |
| 12 | 150 | 120 | 80 | 11 |
| 13 | 270 | 180 | 90 | 2 (God Worms) |
| 14 | 210 | 150 | 80 | 9 |
| 15 | 150 | 120 | 90 | 13 (Indestructible Land) |
| 16 | 0 | 0 | never | none |

Lesson 16 reads past the end of WA.exe's tables, so any longer time gives
gold and nothing is unlocked.

The mission screen opens missions up to the first one without a medal, and
basic training opens 11 missions a stage: a mission past the stage times
11 does not start, and the first one waits for stage 1. WA.exe plays basic
training as one run, from the part the team's stage reached. WORMHEAD shows
each training lesson as its own row, and opens every lesson and every
mission from the start. It still counts each medal, attempt, stage and
unlock into the team as WA.exe does.

WA.exe matches a team in the round's results to the match's team by its
name; WORMHEAD takes the match's teams in order, which is the same unless
two teams share a name.

## 11. Deathmatch

WA.exe's Deathmatch screen plays a saved team against computer teams that
its rank calls for. `wh/game/missions/deathmatch.hh` follows it, and the app
shows it as the Deathmatch page behind Single player.

The rank is the team's `deathmatch_rank`, 0 to 40. Its step is the rank
halved, at most 20, which names the rank (`TEAMRANK_0` to `TEAMRANK_20` in
the game's words) and picks the line-up:

| Step | Team's worms | Computer teams (level x worms) |
|---|---|---|
| 0 | 8 | 1x1, 1x1, 1x1 |
| 1 | 8 | 1x2, 1x1, 1x1 |
| 2 | 8 | 1x2, 1x2, 1x2 |
| 3 | 8 | 1x2, 1x2, 1x2, 1x2 |
| 4 | 8 | 2x2, 1x2, 1x2, 1x2, 1x2 |
| 5 | 8 | 2x4, 1x4, 1x2 |
| 6 | 8 | 3x6, 1x4 |
| 7 | 6 | 3x2, 3x2, 2x4 |
| 8 | 6 | 5x4, 1x6 |
| 9 | 6 | 4x2, 4x2, 4x2, 3x2, 2x2 |
| 10 | 6 | 4x6, 2x2, 2x2 |
| 11 | 6 | 4x4, 3x3, 3x2, 3x1 |
| 12 | 6 | 4x8, 4x1, 1x1 |
| 13 | 4 | 5x4, 1x4 |
| 14 | 4 | 5x2, 4x2, 4x2, 4x2, 4x2 |
| 15 | 4 | 5x4, 4x4 |
| 16 | 4 | 5x4, 4x4, 3x2 |
| 17 | 4 | 5x8, 1x2 |
| 18 | 4 | 5x6, 4x6 |
| 19 | 2 | 5x5, 4x4, 3x3, 2x2, 1x1 |
| 20 | 2 | 5x5, 5x4, 5x3, 5x2, 5x1 |

The player's team is in alliance 0 and the computer teams all share
alliance 1. The computer team in place n (from 1) is named
`TEAM_COMP_n_NAME` and its worms `TEAM_COMP_n_WORM_1` to `_8` in the game's
words, a name only for each worm it has. It speaks with the voice of the
player's country (section 12) and plays the game's `scifisynth.wav` fanfare. Its flag is the one the
lobby gives a computer team: for player byte p (minus 20 times the level),
level (-p + 19) / 20 picks `User\Flags\Default\cpuflag<level>.bww`, a BMP
read as any flag. A flag that does not read stays blank. The match is on the built-in Intermediate scheme,
with one win needed, on a random map. Its seed, which also starts the rolling
seed, is the time's remainder by 210516, times 10201, plus 10200. The
Escape menu offers no draw, sudden death, or win, as in an online game.

When the match ends, the team is judged:

- A match quit, or one whose round is still playing, lowers the rank by 1
  and counts no game.
- A won match leads the standings with the player's team, at an end that
  is neither a draw nor a fault. Under a snapshot rule, the match must have
  lasted 15 seconds and its last turn 5. A win raises the rank by 2. A win
  from rank 38 or 39 reaches 40, which no win passes, and grants unlock 2
  (God Worms).
- Any other end is a loss, which lowers the rank by 1. No rank goes below 0.

A match that ended adds to the team's Deathmatch column of statistics, not
its multiplayer column: a game won when its wins are 1 or more, else a game
lost; its worms' kills; and, as killed, its worms with no health left. The
team is then saved.

One Deathmatch was played in WA.exe and compared. A team of rank 0 lost
all 8 of its worms to its own shots:

- WA.exe recorded the map as a seeded random map (kind -1) whose seed fits
  the formula above. wh-sim plays that recording with its start checksum
  and every sync point equal.
- WA.exe added 1 game lost and 8 killed to the team's Deathmatch column and
  no kills, and left the rank at 0, as this section has it.
- WA.exe wrote the team file only when the game was quit: not when the match
  ended, nor when its screens were left. WORMHEAD saves the team as soon as
  the match ends. The statistics saved are the same.

## 12. Quick CPU

WA.exe's Quick CPU, on the Single player screen, starts a match at once: no
saved team plays. `wh/game/missions/quick_cpu.hh` follows it, and the app
shows it as the Single player page's fourth row.

- The player's team is the language's own: `TEAM_HUMAN`, its worms
  `TEAM_HUMAN_WORM_1` to `_4`, in alliance 0, with 4 worms, no handicap, the
  voice of the player's country, no fanfare, gravestone 1 and the flag of
  the player's country.
- One computer team plays it: place 1's names, voice and fanfare as in a
  Deathmatch, in alliance 1, with 4 worms and gravestone 2. Its player byte
  is -99, which no team editor level gives: WA's computer plays it with
  skill 99, and its flag is level 5's.
- The match is on the built-in Intermediate scheme as it is, with no change
  to the wins needed, on a random map seeded as a Deathmatch's.
- The Escape menu offers no draw and no win, but does offer sudden death.
- The match counts for nothing: no statistics, no save. WA.exe goes back to
  the Single player screen.

The player's country is the one WA.exe takes from Windows' region (the
home location, else the system's language and region). It picks the
default speech bank, as it does for a new team, and the flag
`User\Flags\Default\<country>.bmp`. For a country WA.exe doesn't know the
voice is English and the flag the United Kingdom's. WORMHEAD's player has
no country yet, so both teams speak English and the player's team has the
United Kingdom's flag. On a machine set to the United States, WA.exe gave
both teams the American voice and the player's team the United States
flag.

A recording's name gives in brackets the screen that started the match:
"Offline" from the offline screen, "Online", "Mission", "Training",
"Deathmatch" or "Quick CPU".

## 13. Not verified

- Windows versions other than Windows 11 (build 26200), Wine, and system
  code pages other than 1252: bytes >= 0x80 in section/key names may fold or
  split differently (DBCS lead bytes). The game's files are pure ASCII. The
  UTF-16 test for BOM-less files is not reproduced.
- That the match setup lists the roster as human team then CPUTeam1.. in
  file order (the loading writes worms and ammo assuming it).
- Codes 8..11, 15, 16 and SET_FLAG/CLEAR_FLAG were read in WA.exe's match
  code, not yet watched in a match. The meanings of code 19, Score,
  JetPackTimeLimit, the three `menu_without_*` settings, the grave of a CPU
  team, and what a SoundBank that does not exist falls back to: named from
  their effect only.
- WinningCondition values 0..3 beyond their effect on `win_condition`.
- Whether the nine files with descending Turns actually skip those events
  in a match (JUMP_TO_TURN rescans from the first entry, which can revive
  them).
- The `cpuflag` level for TeamSkill 0 (player 0) and how a player-0 CPU team
  is driven.
- The CD's data folders and their paths; only the game's own folder was
  read.
- Whether WA.exe saves a lost mission's failed attempt at once or only
  with the next save of the teams; WORMHEAD saves it at once.
- Whether the training screen offers lesson 16.
- A Deathmatch won, one whose team kills, and a rank's rise to 40 with its
  unlock were read in WA.exe's code, not watched in a match. Only a lost
  match was watched (section 11).
- A Quick CPU was watched in WA.exe under Wine, set to the United States:
  its recording, `[Quick CPU] Player One, ROYALTY`, held the teams as
  section 12 has them, with the American voice for both, and wh-sim played
  all of it. Its Escape menu offered Force Sudden Death and no draw or win.
  Going back to the Single player screen afterwards was read in the code,
  not watched.
