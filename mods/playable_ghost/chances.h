#pragma once

// The ghost's door, light and prop chances, through the game API: the interaction after a pulse
// (GhostActivity.PulseInteraction) runs the door and light chances (in its own body on some builds, as methods of
// their own such as GhostActivity.InteractWithARandomDoor on others) and then the prop chance
// (GhostActivity.InteractWithARandomProp), which draws its own roll before anything else in it. Each roll is a
// draw of Random.RandomRangeInt(0, 100) (roll.h Chance), and inside an aimed interaction it is answered 0, so
// the chain takes the aimed object whatever the type's chance (actions.cpp charges the interaction's cost
// instead). Main thread.
namespace pm::chances {

bool create_hooks();  // before hooks::enable_all
// A draw of Random.RandomRangeInt(min, max) that returned `r`, `inStateChange` when a GhostAI.ChangeState runs:
// what the game gets, 0 for a chance's roll while `aimed`, else `r`.
int draw(int min, int max, int r, bool aimed, bool inStateChange);

}  // namespace pm::chances
