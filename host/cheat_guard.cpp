#include "cheat_guard.h"

#include <string>

#include "GameController.h"
#include "MainManager.h"
#include "Rewards.h"
#include "Steam.h"
#include "game_api.h"
#include "log.h"

namespace pm::host::cheatguard {
namespace {

using pm::api::Original;

bool g_ready = false;  // the hooks were made
bool g_on = false;     // a cheat mod has run in this run

// The save freeze: EasySave3's commit of a written save is skipped, so the save on disk never changes for the rest of
// the run. The temporary copy the writer made is all that changes, and the next write rewrites it from the real save.
void detour_commit(Original<phasmo::ES3IO::CommitBackup> original, void* settings) {
  if (g_on) {
    static bool told = false;
    if (!told) PM_LOG("cheat guard: the save is frozen for this run: the game's saves stop at EasySave3's temporary copy");
    told = true;
    return;
  }
  original(settings);
}

// The contract's mission and challenge checks are skipped, so a cheat run earns nothing from them.
void detour_missions(Original<phasmo::ExitLevel::CheckMissions> original) {
  if (!g_on) original();
}
void detour_challenges(Original<phasmo::ExitLevel::CheckChallenges> original) {
  if (!g_on) original();
}

// No consumable is spent: the saved stock's decrement is skipped.
void detour_remove_amount(Original<phasmo::EquipmentInfo::RemoveAmountOwned> original, void* info, int32_t amount) {
  if (!g_on) original(info, amount);
}

// The reward screen's results fill the screen and also save the contract's money, progress challenges and send the
// seasonal event's score (RewardManager.Results, sdk/internals/contract.md). They run, and each progress part is taken
// out: the totals are set to nothing straight after the rows are built, which is what the results then save; challenge
// progress is dropped; and the screen gets the game's answer for a contract with no seasonal event, so no score is
// sent. The rows still show what the contract would have paid.
void detour_build_rows(Original<phasmo::RewardManager::BuildRows> original, void* screen) {
  original(screen);
  if (!g_on) return;
  phasmo::RewardManager::SetTotals(screen, 0, 0);
  PM_LOG("cheat guard: the reward screen pays nothing: this run is a cheat run");
}
phasmo::RewardEventRow detour_event_row(Original<phasmo::RewardManager::EventRow> original, void* screen) {
  if (!g_on) return original(screen);
  return phasmo::RewardEventRow{};
}
void detour_challenge_progress(Original<phasmo::ChallengesController::ChangeChallengeProgression> original,
                               void* controller, int32_t type, int32_t amount) {
  if (!g_on) original(controller, type, amount);
}

// The experience pay: every call is the reward screen's (its Skip among them).
void detour_add_xp(Original<phasmo::SingleplayerProfile::AddXPAndFunds> original, void* profile, int32_t xp,
                   int32_t money) {
  if (!g_on) original(profile, xp, money);
}

// A death with the difficulty's lose-items set costs the brought equipment at the reward screen. In a cheat run the
// screen's other branch runs instead, the game's own return of it to the player's stock.
void detour_reset_equipment(Original<phasmo::InventoryManager::ResetAllEquipment> original, void* inventory) {
  if (!g_on) {
    original(inventory);
    return;
  }
  phasmo::InventoryManager::ReturnItemstoInventory(inventory);
}

// The save's Cloud Save backup reads the save from EasySave3's cache, the run's save as it is in memory, so the frozen
// file is no shield for it: it is not sent, and the backup keeps the last copy a fair run sent. The caller gets a
// finished Task, as from an async method with nothing to do.
void* detour_backup(Original<phasmo::SaveFileController::CreateBackup> original, void* controller) {
  if (!g_on) return original(controller).raw();
  PM_LOG("cheat guard: the save's cloud backup is skipped: this run is a cheat run");
  return phasmo::Task::get_CompletedTask().raw();
}

// Steam's achievements: every unlock the game makes reaches Steam only through SetAchievement (sdk/systems/
// achievements.md). In a cheat run none is set, and the game is told Steam did not take it.
bool detour_achievement(Original<phasmo::SteamUserStats::SetAchievement> original, void* name) {
  if (!g_on) return original(name);
  return false;
}

}  // namespace

bool create_hooks() {
  using pm::api::hook;
  using pm::api::Twins;
  g_ready =
      hook<phasmo::ES3IO::CommitBackup>(&detour_commit, "cheat guard: the save stays as it was") &&
      hook<phasmo::ExitLevel::CheckMissions>(&detour_missions, "cheat guard: no missions at the end") &&
      hook<phasmo::ExitLevel::CheckChallenges>(&detour_challenges, "cheat guard: no challenges at the end") &&
      hook<phasmo::EquipmentInfo::RemoveAmountOwned>(&detour_remove_amount, "cheat guard: consumables stay") &&
      hook<phasmo::RewardManager::BuildRows>(&detour_build_rows, "cheat guard: the reward screen pays nothing",
                                             Twins::CanonicalOnly) &&
      hook<phasmo::RewardManager::EventRow>(&detour_event_row, "cheat guard: no seasonal event score",
                                            Twins::CanonicalOnly) &&
      hook<phasmo::ChallengesController::ChangeChallengeProgression>(
          &detour_challenge_progress, "cheat guard: no challenge progress", Twins::CanonicalOnly) &&
      hook<phasmo::SingleplayerProfile::AddXPAndFunds>(&detour_add_xp, "cheat guard: no experience pay") &&
      hook<phasmo::InventoryManager::ResetAllEquipment>(&detour_reset_equipment, "cheat guard: equipment comes back") &&
      hook<phasmo::SaveFileController::CreateBackup>(&detour_backup, "cheat guard: no cloud backup") &&
      hook<phasmo::SteamUserStats::SetAchievement>(&detour_achievement, "cheat guard: no achievements");
  if (!g_ready) PM_LOG("cheat guard: its hooks could not be made: no mod whose manifest says cheats can start");
  return g_ready;
}

bool ready() { return g_ready; }

void mark(const char* modId) {
  if (!g_on)
    PM_LOG("cheat guard: %s makes this a cheat run: no progress, and the save stays as it was, until the game closes",
           modId ? modId : "a mod");
  g_on = true;
}

bool on() { return g_on; }

void reset_for_tests() {
  g_on = false;
  g_ready = false;
}

}  // namespace pm::host::cheatguard
