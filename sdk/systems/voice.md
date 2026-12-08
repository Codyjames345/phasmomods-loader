# Voice chat

What a mod author needs about the players' voices: where each is heard, how to read it, and who hears whom. The entries are
in `sdk/map/PlayerVoice.h`; their `///` notes are the authority. Facts were read from decompiled code of Steam build
25811160 (`re/decomp.mjs <key>`) unless said otherwise.

**Recording a voice needs the player's consent.** A mod that keeps what players say sets `recordsVoice` in its manifest, so
the consent notice says so before anyone agrees. A contract only begins once every player's mods are confirmed
([The lobby's rules](../README.md#the-lobbys-rules)), so every voice in it belongs to a player who agreed.

## Where a voice is heard

- **The game's voice chat is Vivox.** Each player's `PlayerVoice` holds two taps on that player's Vivox participant, each a
  `VivoxParticipantTap` on an object with its own `AudioSource`:
  - `PlayerVoice.localTap`, the positional voice, heard where the player stands, with the volume, spatial blend and
    rolloff of the player's own voice source;
  - `PlayerVoice.globalTap`, made by `PlayerVoice.CreateGlobalAudioTap`, which plays in the channel mix: the walkie-talkie.
- **Reading a voice.** `VivoxParticipantTap.DoAudioFilterRead` fills the tap's buffer with the participant's samples,
  interleaved, and returns a negative status on failure. A hook on it sees every other player's voice as samples inside the
  game, on the main thread. Custom Ghosts' Echo records this way. A client's own voice is not in its taps: it is never played
  back to the speaker.
- **Push-to-talk.** `PlayerVoice` keeps the player's voice mode (push to talk, or toggle) and whether it is pressed, and the
  walkie-talkie has its own press. None of these is mapped yet. `VivoxServiceInternal.MuteInputDevice` and
  `VivoxServiceInternal.UnmuteInputDevice` mute and unmute this client's microphone in every channel.

## Who hears whom

- **The dead are silent to the living.** `VoiceVolume.Update` sets a dead player's `VoiceVolume.deathMultiplier` to 0 while
  this client's investigator is alive, and to 1 otherwise. So a dead player is heard by the dead, and by nobody alive.
- `VoiceVolume.Update` reads this client's local Player with no null check, so it throws every frame on a client with none.
  Don't clear `Network.localPlayer` ([Players](players.md)).

## How loud a player talks

`PlayerAudio.loudness` is the value the ghost's two voice checks compare (`PlayerAudio.IsTalkingLoudly`, from the hunt's
`GhostHuntState.Hears` and the idle state's `LevelRoom.ArePlayersTalkingInRoom`). `PlayerAudio.Update` runs on every
client for every player and refreshes it once a second: the louder of the player's two Vivox participants' audio energy,
less 0.4. `IsTalkingLoudly(threshold)` answers true when it is above the threshold (the game passes 0.1), or while the
player transmits on a walkie-talkie, and then zeroes it, so the next ask needs a new refresh. The ghost runs on the
master, so the master's copy is the one its checks read. A sound a mod adds to a player's loudness on the master
(`sdk/api/talk_loudness.h`) is heard by the ghost as that player talking, with every rule the checks apply. The voice's
own positional AudioSource is `PlayerAudio.GetPlayerVoiceAudioSource`.

## Speech recognition

Each client runs the game's own offline voice recognition on its own player, and every phrase it recognises comes
through `SpeechRecognitionController.OnPhraseRecognized`, in a hunt or not. Unless the phrase holds a word of the
recogniser's vocabulary, only the Ouija board gets it. Otherwise, after checks of `LevelValues` and the local player
(`Player.isDead`), it goes to each spirit box (`EVPRecorder.OnPhraseRecognized`), the Monkey Paw, the ghost voice
commands and the Ouija board. A hook sees every phrase, the ones the game ignores too, which is how Ghost Tells' Spirit
hears its name.

Build 26953584 removed the old phrase listener. Its hunt-time check of the ghost's name (`GhostInfo.name`) and the
ghost's reaction to that name went with it. In their place, players give the ghost voice commands (open or close a door,
throw or interact with an object, an event, a sound), which go to the host to accept. Those commands are not mapped yet.
Nothing in the game now adds the ghost's name to the recogniser's vocabulary, so whether a spoken name is still
recognised is not known (a live check).

## The game's sound as a whole

Not run in game: these were read while planning the archived Replay mod (`archive/replay`).

- Unity's `AudioRenderer` mutes the live output while it records, so it is no way to hear the game.
- Windows' per-process loopback needs Windows 11, or Windows 10 build 20348 or later.
- The game's mix can be read from `AudioListener`'s output data, through the engine's own call, on Windows 10 too.
