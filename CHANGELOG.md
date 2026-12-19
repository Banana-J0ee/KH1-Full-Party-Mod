# Changelog

## 1.0.3-epic

Epic Games Store build of 1.0.3.

## 1.0.3

Fixes
- Trinity marks now work when Donald or Goofy is the extra (4th) member.
  Every Trinity mark only checked friend slots 1 and 2 before offering the
  Trinity command; for that check only, the extra member now counts. The
  Trinity move finds Donald and Goofy by character, so the extra member takes
  part, and it is no longer hidden while the move plays. All other party
  checks in the game's scripts are unchanged.
- Room-script full heals now reach the extra member. Each party character's
  room-script part only attaches to that character when it is in friend slot
  1 or 2, so a heal aimed at it (for example after the Unknown in the Chapel)
  did nothing when that character was the extra member, and most heal
  sequences skip the character who "sits out" (with four members, the extra
  member). When a heal sequence runs and one of its targets is the part meant
  for the extra member's character, the extra member is healed. Nothing is
  attached, so scenes are unchanged.
- Helper spots work with the helper as the extra member: the Cave of Wonders
  spots that need Aladdin (including the Treasure Room) and the Hollow Bastion
  spots that need Beast. In those rooms only, the room's "is the helper here"
  check counts the extra member, and from the moment the spot is used until
  the helper's event ends the mod leaves the extra member to the event. Other checks and scenes are
  unchanged.

Changes
- Pause menu: with four party members, the walking figures sit about 3%
  of the screen higher.

## 1.0.2-epic

Port of 1.0.2 to the Epic Games Store release. Same features and fixes as
1.0.2; only the game addresses differ (see "The Epic port" in the README).

## 1.0.2

Fixes
- Crash when a summon ends with the extra member in the party. Big summons
  overflow their model memory into the spot where the extra member's model
  was kept. The extra member's model now has its own memory, away from where
  summons load.
- Changing Donald's or Goofy's weapon while they are the extra member now
  swaps the 3D model right away (only the stats changed before).
- The extra member followed Donald's party commands (attack / regroup): one
  press ordered both. Each press now orders exactly one ally.
- The extra member only ever healed Sora, and Donald and Goofy never healed
  the extra member. The game's own heal rules are unchanged (itself and Sora
  first, same HP/MP thresholds); "the other friend" they consider is now the
  more hurt of the two other party members.

Robustness
- If any patch does not match the game, everything already applied is undone
  and the game runs unmodified.
- Game builds with the same code at other addresses are detected
  automatically.
- `kh1party_debug.txt` / `kh1party_off.txt` also work from the game folder.
- Source code included; the leftover DINPUT8 proxy exports are gone.

## 1.0.0

First release.
