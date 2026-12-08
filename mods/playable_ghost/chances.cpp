#include "chances.h"

#include "GhostAI.h"
#include "roll.h"
#include "runtime.h"

namespace pm::chances {
namespace {

using phasmo::GhostActivity;

roll::Chance g_chance;  // a pulse's interaction or the prop chance began: its rolls are due (roll.h)

void detour_pulse(api::Original<GhostActivity::PulseInteraction> original, void* activity) {
  roll::ChanceScope roll{g_chance, true};  // its door and light rolls are its own draws
  original(activity);
}

bool detour_prop_chance(api::Original<GhostActivity::InteractWithARandomProp> original, void* activity, bool force) {
  roll::ChanceScope roll{g_chance};
  return original(activity, force);
}

}  // namespace

bool create_hooks() {
  return api::hook<GhostActivity::PulseInteraction>(&detour_pulse, "GhostActivity.PulseInteraction") &&
         api::hook<GhostActivity::InteractWithARandomProp>(&detour_prop_chance, "GhostActivity.InteractWithARandomProp");
}

int draw(int min, int max, int r, bool aimed, bool inStateChange) {
  return g_chance.draw(min, max, r, aimed, inStateChange);
}

}  // namespace pm::chances
