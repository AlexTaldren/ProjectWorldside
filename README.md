# Project Worldside

An original large-scale combined arms shooter: infantry, vehicles and aircraft in a persistent three-way war.
This is the prototype, built with Unreal Engine 5.9 and C++.

Right now you can walk, look and jump in a blocky test arena, on your own or on a server, and bots can join that server.

## First-time setup (Windows)

1. Install [Git](https://git-scm.com/downloads/win), which includes Git LFS. Run `git lfs install` once.
2. Install Unreal Engine 5.9 from the Epic Games Launcher.
3. In the Visual Studio Installer, tick **Desktop development with C++** and **Game development with C++**.
   With Visual Studio 2026, also add the **MSVC 14.50** x64/x86 build tools under Individual components.
   That is the version Unreal 5.9 prefers; it refuses 14.51, and 14.50 before 14.50.35723.
4. Clone this repository. If you can, pick a path with no spaces.
5. Double-click `Scripts\Build.bat`. It ends with `BUILD OK`.
6. Double-click `ProjectWorldside.uproject`, then press Play. WASD moves, the mouse looks, and Space jumps.

## Check that multiplayer works

Double-click `Scripts\JoinTest.bat`. It starts a server and two bots on your PC, with no windows,
and ends with `JOIN TEST PASSED` or `JOIN TEST FAILED`. Logs go to `Saved\JoinTest`.

For more bots, run `Scripts\JoinTest.bat -Bots 8 -Seconds 60` in a terminal.

To join a server yourself, open the console in the game with the key under Escape and type `open 127.0.0.1`.

## Dedicated server

There are two ways to run a server:

- **Through the editor program.** This is what the join test does. It works with a Launcher install and is enough for development.
- **As a program of its own**, which is what a rented server machine would run. This needs Unreal built from source:
  [link your Epic and GitHub accounts](https://www.unrealengine.com/en-US/ue-on-github), build the engine from the 5.9 branch, then run
  `powershell -ExecutionPolicy Bypass -File Scripts\PackageServer.ps1 -EnginePath "<source engine folder>"`.

## Where things are

| Path | What it is |
| --- | --- |
| `Source/ProjectWorldside/PWGameMode` | Server rules: who spawns as what, join and leave logging |
| `Source/ProjectWorldside/PWCharacter` | The soldier |
| `Source/ProjectWorldside/PWPlayerController` | Keyboard and mouse controls |
| `Source/ProjectWorldside/PWBotSubsystem` | The bot, turned on with `-PWBot` |
| `Source/ProjectWorldside/PWTestArena` | The arena, used when a map has no player starts |
| `Content/` | Maps and art. Git LFS stores these files |
| `Scripts/` | Build, join test and server packaging |

Maps and other Unreal assets can't be merged, so only one person should change an asset at a time.
