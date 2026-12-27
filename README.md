# Club Pulse 1.0.0 - source code

by nxtgenoutlaw

The full source of `ClubPulse.asi`, a ViceHook plugin for GTA VI on PC (story mode). In a club, the controller vibrates to the beat of the song that is playing.

## Files

| File | What it does |
| --- | --- |
| `src/plugin.cpp` | The plugin itself: start, settings page, and when to vibrate |
| `src/listen.h` | Listens to the sound of the game's own process (Windows process loopback). No microphone, no other programs, nothing recorded or sent |
| `src/beat.h` | Finds the beat in that sound |
| `src/clubs.h` | Where the three clubs are |
| `src/pads.h` | Vibration for Xbox controllers, and PS5 controllers by USB |
| `sdk/` | The ViceHook SDK and the Kerosene addon SDK it is built with, unchanged, with their licences |

## Build

1. Install Visual Studio 2022 or newer with "Desktop development with C++".
2. Run `build.cmd`.
3. The result is `build\ClubPulse.asi`.

`sdk/vicehook-0.27.0/lib/ViceHook.lib` is ViceHook's own import library, from https://github.com/0x000NULL/vicehook.

## Licence

See `LICENSE.txt`. The two SDKs keep their own licences.
