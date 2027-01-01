# Project Worldside

An original large-scale combined arms shooter: infantry, vehicles and aircraft in a persistent three-way war.
This is the prototype, built with Unreal Engine 5.9 and C++.

Right now soldiers can fight each other with the Meridian Compact service rifle in a blocky test arena, on your own PC or
on a server. Health, death and respawning work, friendly fire is always on, and bots can join and fight.

| Key | Action |
| --- | --- |
| WASD, mouse | Move, look |
| Left mouse button | Fire |
| R | Reload |
| Left Shift | Sprint (forwards only) |
| Left Ctrl or C | Crouch |
| Space | Jump |

## First-time setup (Windows)

1. Install [Git](https://git-scm.com/downloads/win), which includes Git LFS. Run `git lfs install` once.
2. Install Unreal Engine 5.9 from the Epic Games Launcher.
3. In the Visual Studio Installer, tick **Desktop development with C++** and **Game development with C++**.
   With Visual Studio 2026, also add the **MSVC 14.50** x64/x86 build tools under Individual components.
   That is the version Unreal 5.9 prefers; it refuses 14.51, and 14.50 before 14.50.35723.
4. Clone this repository. If you can, pick a path with no spaces.
5. Double-click `Scripts\Build.bat`. It ends with `BUILD OK`.
6. Double-click `ProjectWorldside.uproject`, then press Play.

## Play against bots

Double-click `Scripts\Play.bat`. It starts a server, three bots that aim badly, and the game in a window.
Close the game window to stop everything. In a terminal, `-Bots 6` changes the number and `-Hard` makes them aim perfectly.

Pressing Play in the editor gives you the same arena without bots.

## Check that multiplayer works

Double-click `Scripts\JoinTest.bat`. It starts a server and two bots on your PC, with no windows,
and ends with `JOIN TEST PASSED` or `JOIN TEST FAILED`. Logs go to `Saved\JoinTest`.

For more bots, run `Scripts\JoinTest.bat -Bots 8 -Seconds 60` in a terminal.

`Scripts\ShootTest.bat` does the same, but the bots shoot each other. It ends with `SHOOT TEST PASSED` if someone was
killed and came back. Add `-Lag 100` to delay the bots' messages by 100 ms, which tests the lag correction described below.

To play against a second window on your own PC, open the menu next to the Play button, set **Number of Players** to 2 and
**Net Mode** to **Play As Client**, then press Play.

To join a server yourself, open the console in the game with the key under Escape and type `open 127.0.0.1`.

## How shooting works

Your PC shows your shot at once and tells the server where you aimed and when. The server checks your ammo, fire rate and
position, then traces the bullet itself. Because of lag you always see other players slightly in the past, so the server checks the
bullet against where they were on your screen, up to 0.3 seconds back. Only the server takes away health.

The rifle's numbers (damage, fire rate, recoil, magazine, reload time) are at the end of `PWRifleComponent.h` and the start of
`PWRifleComponent.cpp`. They are first guesses: 4 hits kill, in about 0.4 seconds at best.

## Dedicated server

There are two ways to run a server:

- **Through the editor program.** This is what the join test does. It works with a Launcher install and is enough for development.
- **As a program of its own**, which is what a rented server machine would run. This needs Unreal built from source:
  [link your Epic and GitHub accounts](https://www.unrealengine.com/en-US/ue-on-github), build the engine from the 5.9 branch, then run
  `powershell -ExecutionPolicy Bypass -File Scripts\PackageServer.ps1 -EnginePath "<source engine folder>"`.

## Where things are

| Path | What it is |
| --- | --- |
| `Source/ProjectWorldside/PWGameMode` | Server rules: spawning, deaths and respawns, logging |
| `Source/ProjectWorldside/PWCharacter` | The soldier |
| `Source/ProjectWorldside/PWMovementComponent` | Walking, crouching and sprinting speeds |
| `Source/ProjectWorldside/PWHealthComponent` | Health, for anything that can be shot |
| `Source/ProjectWorldside/PWRifleComponent` | The rifle: firing, server checks, reloading, recoil |
| `Source/ProjectWorldside/PWHitRewindSubsystem` | Remembers where soldiers were, and decides what a bullet hit |
| `Source/ProjectWorldside/PWShotMath.h` | The position history and the ammo and fire rate rules |
| `Source/ProjectWorldside/PWHUD` | Crosshair, health, ammo and death message |
| `Source/ProjectWorldside/PWPlayerController` | Keyboard and mouse controls |
| `Source/ProjectWorldside/PWBotSubsystem` | The bot, turned on with `-PWBot` |
| `Source/ProjectWorldside/PWTestArena` | The arena, used until the project has a map of its own |
| `Content/` | Maps and art. Git LFS stores these files |
| `Scripts/` | Build, join test, shoot test and server packaging |

Maps and other Unreal assets can't be merged, so only one person should change an asset at a time.
