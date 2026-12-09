#pragma once

// The cheat guard (the user's rule, 2026-12-09): a mod whose manifest says "cheats" makes the whole run a cheat run.
// From before its pmmod_start until the game closes this client earns no progress and its save on disk never changes,
// whether the mod still runs or the loader has switched it off for a room (a vanilla host's lobby, a public one): what
// the run changed in memory, a free purchase say, would otherwise reach the save with the next ordinary write. Every
// client in a lobby runs the same mods (the host's list is the lobby's list), so a cheat mod in a lobby keeps progress
// off for every player there. The hooks are the host's, made once the player agreed; a cheat mod is refused when they
// could not be made. Main thread.

namespace pm::host::cheatguard {

/// Makes the guard's hooks on the game: the save's commit and its cloud backup, the contract's missions and challenges,
/// the reward screen, experience, consumables, the lose-equipment branch and Steam's achievements. False when one could
/// not be made: then no cheat mod starts.
bool create_hooks();

/// Whether the guard's hooks were made, so a cheat mod may start.
bool ready();

/// Makes this run a cheat run, for `modId` (logged once). Stays on until the game closes.
void mark(const char* modId);

/// Whether this run is a cheat run.
bool on();

/// For tests: forgets the cheat run and the hooks.
void reset_for_tests();

}  // namespace pm::host::cheatguard
