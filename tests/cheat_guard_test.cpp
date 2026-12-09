// The cheat guard (host/cheat_guard.h): before a cheat mod has run every hooked call reaches the game; from then on, for
// the rest of the run, the save is not committed and no progress is paid, whatever runs.

#include <atomic>
#include <string>
#include <type_traits>

#include "GameController.h"
#include "MainManager.h"
#include "Rewards.h"
#include "Steam.h"
#include "cheat_guard.h"
#include "check.h"
#include "fake_game.h"
#include "game_api.h"

namespace pm::hooks {
std::atomic<int> g_inflight{0};
}  // namespace pm::hooks

namespace {

namespace fake = pm::fake;
namespace map = pm::map;
namespace guard = pm::host::cheatguard;

// What reached the game.
int g_commits = 0, g_missions = 0, g_challenges = 0, g_removed = 0, g_rows = 0, g_events = 0, g_progress = 0, g_xp = 0,
    g_reset = 0, g_returned = 0, g_backups = 0, g_achievements = 0;
int g_backupTask = 0, g_doneTask = 0;  // the Task the game's backup gives, and Task.CompletedTask
int g_totalMoney = -1, g_totalXp = -1;

void fake_commit(void*, const void*) { ++g_commits; }
void fake_missions(const void*) { ++g_missions; }
void fake_challenges(const void*) { ++g_challenges; }
void fake_remove(void*, int32_t, const void*) { ++g_removed; }
void fake_rows(void*, const void*) { ++g_rows; }
phasmo::RewardEventRow fake_event(void*, const void*) {
  ++g_events;
  phasmo::RewardEventRow row;
  row.words[0] = 1;
  return row;
}
void fake_progress(void*, int32_t, int32_t, const void*) { ++g_progress; }
void fake_xp(void*, int32_t, int32_t, const void*) { ++g_xp; }
void fake_reset(void*, const void*) { ++g_reset; }
void fake_return(void*, const void*) { ++g_returned; }
void* fake_backup(void*, const void*) {
  ++g_backups;
  return &g_backupTask;
}
void* fake_completed(const void*) { return &g_doneTask; }
bool fake_achievement(void*, const void*) {
  ++g_achievements;
  return true;
}
void fake_totals(void*, int32_t money, int32_t xp, const void*) {
  g_totalMoney = money;
  g_totalXp = xp;
}

template <class W>
void* hooked() {
  return fake::enter(W::desc.key);
}
template <class M>
using W = std::remove_cvref_t<M>;

void give() {
  fake::reset();
  guard::reset_for_tests();
  g_commits = g_missions = g_challenges = g_removed = g_rows = g_events = g_progress = g_xp = g_reset = g_returned = 0;
  g_backups = g_achievements = 0;
  g_totalMoney = g_totalXp = -1;
  const auto method = [](const pm::sdk::EntryDesc& d, auto fn) { fake::method(d, reinterpret_cast<void*>(fn)); };
  method(map::ES3IO_CommitBackup, &fake_commit);
  method(map::ExitLevel_CheckMissions, &fake_missions);
  method(map::ExitLevel_CheckChallenges, &fake_challenges);
  method(map::EquipmentInfo_RemoveAmountOwned, &fake_remove);
  method(map::RewardManager_BuildRows, &fake_rows);
  method(map::RewardManager_EventRow, &fake_event);
  method(map::ChallengesController_ChangeChallengeProgression, &fake_progress);
  method(map::SingleplayerProfile_AddXPAndFunds, &fake_xp);
  method(map::InventoryManager_ResetAllEquipment, &fake_reset);
  method(map::InventoryManager_ReturnItemstoInventory, &fake_return);
  method(map::RewardManager_SetTotals, &fake_totals);
  method(map::SaveFileController_CreateBackup, &fake_backup);
  method(map::Task_get_CompletedTask, &fake_completed);
  method(map::SteamUserStats_SetAchievement, &fake_achievement);
  std::string missing;
  pm::api::bind(fake::host(), missing);
}

// Every hooked call the game makes at the end of a contract and when it saves.
void play_the_end() {
  int screen = 0, info = 0, profile = 0, inventory = 0, settings = 0;
  using Commit = W<decltype(phasmo::ES3IO::CommitBackup)>;
  using Missions = W<decltype(phasmo::ExitLevel::CheckMissions)>;
  using Challenges = W<decltype(phasmo::ExitLevel::CheckChallenges)>;
  using Remove = W<decltype(phasmo::EquipmentInfo::RemoveAmountOwned)>;
  using Rows = W<decltype(phasmo::RewardManager::BuildRows)>;
  using Event = W<decltype(phasmo::RewardManager::EventRow)>;
  using Progress = W<decltype(phasmo::ChallengesController::ChangeChallengeProgression)>;
  using Xp = W<decltype(phasmo::SingleplayerProfile::AddXPAndFunds)>;
  using Reset = W<decltype(phasmo::InventoryManager::ResetAllEquipment)>;
  reinterpret_cast<void (*)(void*, const void*)>(hooked<Commit>())(&settings, nullptr);
  reinterpret_cast<void (*)(const void*)>(hooked<Missions>())(nullptr);
  reinterpret_cast<void (*)(const void*)>(hooked<Challenges>())(nullptr);
  reinterpret_cast<void (*)(void*, int32_t, const void*)>(hooked<Remove>())(&info, 1, nullptr);
  reinterpret_cast<void (*)(void*, const void*)>(hooked<Rows>())(&screen, nullptr);
  const phasmo::RewardEventRow row =
      reinterpret_cast<phasmo::RewardEventRow (*)(void*, const void*)>(hooked<Event>())(&screen, nullptr);
  CHECK((row.words[0] == 1) == !guard::on());  // in a cheat run the game's answer for no seasonal event
  reinterpret_cast<void (*)(void*, int32_t, int32_t, const void*)>(hooked<Progress>())(&screen, 1, 1, nullptr);
  reinterpret_cast<void (*)(void*, int32_t, int32_t, const void*)>(hooked<Xp>())(&profile, 100, 50, nullptr);
  reinterpret_cast<void (*)(void*, const void*)>(hooked<Reset>())(&inventory, nullptr);
  using Backup = W<decltype(phasmo::SaveFileController::CreateBackup)>;
  using Achievement = W<decltype(phasmo::SteamUserStats::SetAchievement)>;
  int controller = 0, name = 0;
  void* task = reinterpret_cast<void* (*)(void*, const void*)>(hooked<Backup>())(&controller, nullptr);
  CHECK(task == (guard::on() ? static_cast<void*>(&g_doneTask) : static_cast<void*>(&g_backupTask)));
  const bool set = reinterpret_cast<bool (*)(void*, const void*)>(hooked<Achievement>())(&name, nullptr);
  CHECK(set == !guard::on());  // Steam took it, or the game is told it did not
}

void a_run_without_a_cheat_mod_is_left_alone() {
  give();
  CHECK(guard::create_hooks() && guard::ready());
  CHECK(!guard::on());
  play_the_end();
  CHECK(g_commits == 1 && g_missions == 1 && g_challenges == 1 && g_removed == 1 && g_rows == 1 && g_events == 1);
  CHECK(g_progress == 1 && g_xp == 1 && g_reset == 1 && g_returned == 0 && g_backups == 1 && g_achievements == 1);
  CHECK(g_totalMoney == -1);  // the totals the rows built stand
}

void a_cheat_run_earns_nothing_and_saves_nothing() {
  give();
  CHECK(guard::create_hooks());
  guard::mark("phasmomods.dev-menu");
  CHECK(guard::on());
  play_the_end();
  CHECK(g_commits == 0 && g_missions == 0 && g_challenges == 0 && g_removed == 0 && g_events == 0);
  CHECK(g_progress == 0 && g_xp == 0 && g_reset == 0 && g_backups == 0 && g_achievements == 0);
  CHECK(g_rows == 1 && g_totalMoney == 0 && g_totalXp == 0);  // the rows still show; the totals pay nothing
  CHECK(g_returned == 1);  // the game's own return of the brought equipment
  // It lasts: marking again changes nothing, and nothing turns it off.
  guard::mark("phasmomods.dev-menu");
  play_the_end();
  CHECK(g_commits == 0 && g_xp == 0);
}

void no_hooks_no_cheat_mod() {
  give();
  fake::forget(map::ES3IO_CommitBackup);
  std::string missing;
  pm::api::bind(fake::host(), missing);
  CHECK(!guard::create_hooks());
  CHECK(!guard::ready());
}

}  // namespace

int main() {
  a_run_without_a_cheat_mod_is_left_alone();
  a_cheat_run_earns_nothing_and_saves_nothing();
  no_hooks_no_cheat_mod();
  return g_failures ? 1 : 0;
}
