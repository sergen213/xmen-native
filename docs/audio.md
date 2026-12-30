# Sound

The game talks to DirectSound 8 only. `src/win32/dsound.cpp` implements it, `src/audio` mixes, SDL3 plays the result through
PipeWire, PulseAudio or ALSA.

## What the game does

Read from the code of `Xmen.exe` 444ddaa60ee7 and seen in runs of the game on this implementation. Not yet compared with a recording
of the original under Windows or Wine.

| User | Code | Buffers |
|---|---|---|
| ZSND banks (`.zsd`): effects | create `0x47a500`, start-up `0x47a000` | mono 16-bit at 32 kHz and odd rates near it; flags `0xb0` (3D, frequency, volume) with the "no virtualization" algorithm, or `0xe0` (pan instead of 3D) when 3D sound is off; at most 24 sounding, 256 kept, each released after 10 idle seconds |
| ZSND streams (`.zss`): music, speech | create `0x47cfb0`, thread `0x47cd60` | flags `0xe0`, looping, refilled every 10 ms behind the play cursor in halves; the game makes two of 256 KiB per level, one stereo and one mono, and sets the rate for each sound |
| Films, in the original by CRI Sofdec (`0x657290`); now `src/films/player.cpp`, straight into the mixer | one voice with both tracks added | Two tracks at once: the intro plays two of its four audio tracks, which are identical there, so it is 6 dB louder than one and clips now and then |

- Both DirectSound objects come from ordinal 11 (`DirectSoundCreate8`) and use the PRIORITY level.
- The primary buffer is set to 44.1 kHz and released. A second one with 3D control gives the listener.
- The game sets rolloff 0, Doppler 0 and minimum and maximum distance 0: DirectSound only pans. The engine works out the
  loudness itself and passes it to `SetVolume`.
- Listener and source positions are deferred and committed once per frame.
- `GetStatus` must return exactly 1 or 5 for a playing buffer; the engine compares the whole value.
- Of all interface identifiers only those of the 3D buffer and the listener are in the program. There is **no EAX**, property set,
  notification, capture or effect identifier.

## Decisions

- **EAX is not reported.** Nothing in the program could ask for it. `IKsPropertySet` exists, as on Windows, and knows no set.
- **The machine has no mixing hardware**, like every Windows since Vista: `GetCaps` reports no hardware buffers, and
  `DSBCAPS_LOCHARDWARE` fails. `DSSCL_WRITEPRIMARY` is refused.
- Interfaces not used by the game (notifications, cones, Doppler, duplicates, `WAVEFORMATEXTENSIBLE`, enumeration) follow the
  documentation. Reference counts are per interface. `Get...` of a 3D setting returns the committed value, not the deferred one
  [inference; the documentation does not say].
- A wrong `nBlockAlign` in a PCM format is corrected instead of refused.
- Buffers without `DSBCAPS_GLOBALFOCUS` fall silent, but keep running, when the window loses the focus. That is DirectSound's rule
  and applies to all buffers of this game. The application reports the focus with `sound_mixer().set_focused()`.

## Mixer

48 kHz, float, 2, 6 or 8 channels. The callback takes no lock and allocates nothing: settings and cursors pass through
sequence-checked cells (`seqcell.h`).

- **Cursors** follow a smoothed device clock between callbacks and never go back. The clock runs half a callback behind the
  newest callback, so a late one does not stop it. The write cursor is one callback ahead of what has been mixed.
- **Without a device** a timer keeps the cursors moving; otherwise streams and films would hang.
- **Offline** (`set_sound_offline()`) sound and cursors follow the guest's clock, also when that is a manual one, for repeatable runs.
- **Rate conversion**: linear, or a 32-tap windowed sinc filter (`Quality::Sinc`) that also suppresses aliases.
- **3D**: equal-power panning between left and right, or between the two nearest speakers with surround. The exact pan law of the
  original's DirectSound is not known; this one is as loud in front as an unpanned sound.
- **Headphones** (off by default): spherical-head model with time difference and head shadow. The game itself asks for no
  virtualization, so this differs from the original.
- **Groups**: effects, music, speech and films have their own volume, on top of the game's own sliders. Streams are told apart by
  the code that creates the buffer and by the channel count: stereo is music, mono is speech. The stream library in `src/sounds`
  says so itself (`win32::MakingStreamBuffers`); the original's (`XMN_PORT=original`) is known by its addresses. In the supplied
  files all 189 stereo streams are outside the speech banks (`v*.zss`), whose 2684 entries are all mono. One mono ambience, in
  `iceslide.zss`, counts as speech.
- **Devices**: SDL follows the system default. A chosen device that disappears is replaced by the default one, and used again when it
  comes back.
- `Mixer::statistics()` reports driver, underruns (late callbacks, an estimate), clipped samples and load.

## Tests

`tests/audio`: `test_audio` uses synthetic waves and a manual clock (pitch, loops, cursors, distance, cone and Doppler formulas,
speakers, notifications, allocations, threads). `test_dsound` makes the COM calls of the game through 32-bit code without a device.

`tests/sounds`: the game's sound library (`src/sounds`) on made-up banks, tracks and stream files, with our DirectSound.

With the real game (offline output, no window), the recorded output was compared with the decoded files:

| Sound | Result |
|---|---|
| Music `mus_XmenTheme_cmb_lp_01.wav`, level Alk.AlkWOB, 28 s | correlation 1.0000 and no drift wherever nothing else plays; level 0.6847, exactly the -3.29 dB the game set |
| Film `intro.sfd`, 10 s | both tracks at level 1.0 and 30 samples apart, without drift |

Not tested: real devices, surround hardware, and listening.
