# Emotes

A wheel of dances, eight to a page. Hold the wheel's key, pick a dance and let go: your investigator dances it with
its song, every other player sees and hears it, and the ghost hears the song as you talking. The mod's own dances sit
on the wheel first; other mods' emote packs add theirs after, each pack in its file order and the packs in id order.
The design is `docs/superpowers/specs/2026-11-10-emotes-design.md`.

## The dances

Clockwise from the top of the wheel, eight to a page, in alphabetical order: Build Up, Crackdown, Disco Fever, Electro
Swing, Floss, Forget Me Not, Get Griddy, Groove Jam, I'm Diamond, Lavish, Monster Mash, Never Gonna, Orange
Justice, Running Man, Savor The W, Say So, Scenario, Smooth Moves, Sprinkler, Stride, Sway, Take The L, The Macarena and True
Heart. Each repeats until something ends it, and each song loops on its own, cut to the loop the
emote pack tool measured, whatever its dance's length. Build Up and Never Gonna start with an intro (Build Up's song has
one too, and so does Forget Me Not's), and Get Griddy, Running Man and Stride walk while they
dance.

## Controls

| | Open the wheel | Pick | Play | Turn pages |
| --- | --- | --- | --- | --- |
| Keyboard and mouse | hold N | move the mouse toward a dance | let go of N | scroll the wheel |
| Gamepad | hold D-pad up | push the right stick toward a dance | let go of D-pad up | left and right bumpers |
| VR | press X on the left controller | point the right controller at a dance | pull the right trigger | point beside the page number and pull the right trigger |

The key's default is N on a keyboard and D-pad down on a gamepad. The game already uses D-pad down for the torch, so the
gamepad falls back to D-pad up. If a game update takes a default and its fallback, the key starts with no key on that
device, and its row in the keybinds menu shows none until the player picks one. Rebind it in the game's own keybinds
menu, where it has a row of its own; the mod remembers the rebinding. Letting go with the mouse or stick at rest plays nothing. Pressing
the VR button again closes the wheel. The wheel stays shut while the journal or the pause screen is open.

With more than eight dances the wheel turns pages. Scrolling down and the right bumper go to the next page, scrolling
up and the left bumper to the previous, and the pages wrap: one turn past the last shows the first. In VR, point the
right controller at the game's bumper glyph on one side of the page number and pull the right trigger. A row over the
wheel shows the page number ("2 / 3") between a glyph for each page control: a mouse scrolling up on the left and
one scrolling down on the right on keyboard and mouse, the game's own bumper glyphs on a gamepad. It hides while the
wheel has a single page. The wheel reopens on the page you last viewed while the mod has been running. While the wheel
is open, the game actions bound to those page controls (the item swap on the scroll wheel, push-to-talk on the bumpers) are paused and
come back when the wheel closes for any reason. A paused action is paused on every key it is bound to, so push-to-talk's
keyboard key does not talk while the wheel is open either.

## While you dance

- The camera eases out behind you so you can watch, and back in when you stop. The mouse still turns it: within 90
  degrees either side your body keeps facing the way it started, and past that it turns to keep the camera 90 degrees
  behind. In VR the view never moves; your own body shows instead, so look down to watch.
- What you hold stays in your hand.
- Head-mounted gear (the head camera) rides the dancing head on every dancer's body, and goes back to where the game
  hung it when the dance ends.
- Moving more than half a metre, using, placing, picking up, dropping or throwing an item, opening a door, flipping a
  light switch, crouching, or dying ends the dance. Switching items does not.
- Some dances walk while they dance. Hold forward and the dancer takes its walking clip, and the half-metre rule moves
  along with you: walking forward never ends the dance. Let go of forward for 0.2 seconds and the standing clip comes
  back, a sprint ends the dance, and a sideways or backward step is measured from where the walk stopped. In VR the
  mod cannot read the game's move input, so a walking dance stands.
- A dance with an intro plays its intro clip once before its loop, and a dance with an intro song plays that song once
  before its looping song starts. Every player times the intro's end on their own clock, and walking forward during
  a walking dance's intro skips the rest of it.
- Every dance's song plays at the same loudness: each is brought to one level from its measured loudness file, so no
  dance is much louder or quieter than another, and the Emotes volume on the audio page sets them all.
- The song plays from you and falls off with distance as your voice does. The ghost hears it through the same check it
  uses for voices, so dancing near it is as risky as shouting.
- The dead may dance too: other dead players see it, and the living do not.

## Dancing together

Sway is a synced dance: a second player can join in and dance its other part beside you. The design is
`docs/superpowers/specs/2026-11-13-synced-emotes-design.md`.

- **The prompt.** Stand within 3 metres of someone dancing Sway and look at them: "Join" shows over their head beside
  the game's Pickup key. That is E on a keyboard (or whatever you rebound Pickup to), the game's own glyph for the
  west button on a gamepad, and the right trigger's glyph in VR. It shows only while you could start a dance
  yourself, after the dancer's intro, while nobody has joined them yet, and while the spot beside them has room for you
  on solid ground. It also hides while the game's own Pickup would act on something in front of you, such as a door,
  a light switch or an item, so one press never does both.
- **Joining.** Press E (the gamepad's west button, or the right trigger in VR). The dancer's game takes the first
  player to ask, and you glide in 0.6 seconds to their left, 1.3 metres away, then dance the second part from the
  point they have reached. The first dancer carries on without a jump.
- **Facing.** A dance whose pack asks for it (Sway does) has the pair turn to face one another: you glide in looking
  at the first dancer, and they turn to you over the same 0.6 seconds. The spot never moves, and neither body turns
  with its camera afterwards. Other synced dances keep both facing the way the join was made at.
- **Together.** Each dancer hears the pair's song as their own, from their own body; everyone else hears one copy from
  the point between the dancers, moving as they move. The ghost still hears one song per pair, the first dancer's. A
  synced dance may have a synced song of its own, which replaces the first dancer's from the same point when someone
  joins; Sway has none.
- **Stopping.** Whatever ends one dancer's dance (moving away, an action, the journal or pause screen, a death, leaving,
  or picking another dance) ends the other's too.

## Files

The mod is `mods/emotes`. Its dances, songs and icons are in `emotes.bundle`, built in the private assets repository
(`unity/emotes-bundle`) and pinned in `tools/payload.psd1`. Each song's measured loudness is
`assets/loudness/<dance>.txt`, which the emote pack tool (`tools/emote_pack.ps1`, `sdk/unity/com.phasmomods.emote-tools`) writes with the bundle, and the dances are listed in `assets/emotes.json`. The wheel's colours and sizes are placeholders in
`mods/emotes/wheel_style.h`, and the dances' names are in its string table. Other mods' emote packs, data-only mods
this mod reads, are documented in `sdk/guides/emotes.md` ("An emote pack"), with a worked example in
`sdk/examples/example_emote_pack/`.
