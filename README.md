# Project Worldside

An original large-scale combined arms shooter: infantry, vehicles and aircraft in a persistent three-way war.
This is the prototype, built with Unreal Engine 5.9 and C++.

Right now the Meridian Compact and the Veyl Brood fight over five linked bases on a blocky map, on your own PC or on a server.
Compact riflemen carry the service rifle, and Brood Warriors fire spines. The Compact has tanks and gunships, and the Brood has
siege beasts and Wyrms. Bots fill both sides, and use vehicles too. Friendly fire is always on.

| Key | Action |
| --- | --- |
| WASD, mouse | Move, look |
| Left mouse button | Fire |
| R | Reload (the Brood has no reload: its spines grow back) |
| E (hold) | Hack or root into a base's console |
| E (press) | Get into a vehicle, or out of it |
| Left mouse button (supply truck) | Deploy or pack up, to fill up at home or unload at a base |
| F | Change seat in a vehicle |
| T | Switch sides |
| Left Shift | Sprint (forwards only) |
| Left Ctrl or C | Crouch |
| Space | Jump |
| In the air | W, S, A and D fly, Space and C go up and down, and the mouse steers |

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

Press Play in the editor. Bots fill each side up to 6 soldiers, you included. To change that, open the console with the key under
Escape and type `pw.Bots 10` (or `pw.Bots 0` for none).

`Scripts\Play.bat` does the same with a separate server and the game in its own window, which is closer to real online play.
Close the game window to stop both. In a terminal, `-Bots 10` changes the number.

## How bases change hands

The five bases are linked: each gate is next to the three in the middle, and the middle ones are next to Crossing.

1. You can only attack a base that is next to one your side holds. Your own gate is always open to you.
2. Hold E at the console in the middle of the base. Humans hack for 4 seconds, and the Brood roots for 6.
3. That starts a timer: 30 seconds for a hack, 24 for roots. It stands still while an enemy of the attackers is within 20 metres.
4. A defender can stop it by holding E at the console. Losing every link to the base also ends the attack.
5. When the timer runs out, the base changes hands and its spawn tubes or nest start working for the new side.

You respawn at the closest safe base your side holds, or at home. A side that takes all five wins, and 15 seconds later the war
starts again. The home behind each gate can't be taken, and it hurts enemies who walk in.

The times are at the top of `PWCaptureRules.h`, and the map is in `PWBattlefield.cpp`.

## Vehicles

Each home has six pads: two for ground vehicles, in line with the outer gates, two for flyers, closer to where you appear, and two
for supply trucks at the far ends. Each base also has a pad that makes a ground vehicle for whoever holds it.
Walk up to one and press E. A lost vehicle is replaced after 30 seconds.

| Vehicle | Side | Seats | Good at |
| --- | --- | --- | --- |
| Tank | Compact | Driver with a cannon, gunner with a machine gun | Destroying vehicles from far away |
| Gunship | Compact | Pilot with rockets, gunner with a nose turret | Hovering over a fight |
| Siege Beast | Brood | Handler who lobs bile, rider who fires spines | Clearing a base with big explosions |
| Wyrm | Brood | One rider who spits acid | Fast attacks. It flies where you look |

- The camera is behind the vehicle. Your gun points at the crosshair, which turns red where the gun can't reach.
- You can get out in the air, and falling doesn't hurt. Everyone inside dies with the vehicle.
- Rifles and spines do little to a tank or a siege beast, and about twice as much to a flyer.
- Vehicles repair themselves in their own home. A tank or siege beast runs over enemies on foot.
- Bots leave one of each kind for people, and one gets in as your gunner if you stop near it.

The numbers are in `PWVehicles.cpp`, and the pads are in `PWBattlefield.cpp`.

## Base energy

Every base holds up to 1000 energy. The strip under its name at the top of the screen shows how much is left. It turns
from green to yellow to red.

- A soldier who appears at a base costs it 5, and a vehicle 50. Enemy cannons, bile, rockets and acid that hit it cost some too: a tank
  shell costs about 10. Rifles and machine guns cost nothing.
- At zero the power fails: shields drop, soldiers wait 15 seconds to respawn there instead of 5, and its pad makes no vehicles.
  All of it works again once the base has 100. Only losing the base stops respawning there.
- A base that changes hands keeps what it had.
- Bring more with a Supply Truck (Compact) or a Bearer (Brood). It starts empty. Stop in your home and press the left mouse button to
  fill up, which takes 30 seconds. Then do the same in one of your bases to unload. You can get out meanwhile.
- A full load is 1500, enough for one and a half bases, and unloads at 50 a second. A loaded truck that is destroyed blows up hard.

This follows the silos and ANTs of Planetside 1, except that heavy fire drains a base, and that an empty base stays yours.

The numbers are in `PWEnergyRules.h` and `PWSupplyVehicle.h`.

## Check that multiplayer works

Double-click `Scripts\JoinTest.bat`. It starts a server and two bots on your PC, with no windows,
and ends with `JOIN TEST PASSED` or `JOIN TEST FAILED`. Logs go to `Saved\JoinTest`.

For more bots, run `Scripts\JoinTest.bat -Bots 8 -Seconds 60` in a terminal.

`Scripts\ShootTest.bat` does the same, but the bots shoot each other. It ends with `SHOOT TEST PASSED` if someone was
killed and came back. Add `-Lag 100` to delay the bots' messages by 100 ms, which tests the lag correction described below.
Add `-Brood` to test the spines instead of the rifle. Both tests use a small arena without bases.

`Scripts\CaptureTest.bat` sends four bots to the battle map. It ends with `CAPTURE TEST PASSED` if a base was taken.
`Scripts\VehicleTest.bat` does the same with bots that drive and fly. It needs a vehicle to be entered and one to be hit.
`Scripts\SupplyTest.bat` starts the bases with little energy. It needs a bot to bring more.

To play against a second window on your own PC, open the menu next to the Play button, set **Number of Players** to 2 and
**Net Mode** to **Play As Client**, then press Play.

To join a server yourself, open the console in the game with the key under Escape and type `open 127.0.0.1`.

## Check how large a battle can get

Close other heavy programs, then double-click `Scripts\ScaleTest.bat`. It fills the battle with bots in stages, from 32 to 500
soldiers, and makes the server do the sending work for as many connected players. It takes about 10 minutes. In the results, `work`
is how many milliseconds the server needs for each update. It has 33 for 30 updates a second.

`Scripts\ScaleTest.bat -Draw` measures how fast the game draws instead. More options are at the top of `ScaleTest.ps1`.

## How shooting works

Your PC shows your shot at once and tells the server where you aimed and when. The server checks your ammo, fire rate and
position, then traces the bullet itself. Because of lag you always see other players slightly in the past, so the server checks the
bullet against where they were on your screen, up to 0.3 seconds back. Only the server takes away health.

Spines take time to fly, so the server follows each one and checks it against where everyone was at each moment.

The rifle's numbers (damage, fire rate, recoil, magazine, reload time) are at the end of `PWRifleComponent.h` and the start of
`PWRifleComponent.cpp`. The spines' are in the same places in `PWSpineLauncherComponent`. They are first guesses: 4 hits kill, in about 0.4 seconds at best.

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
| `Source/ProjectWorldside/PWCharacter` | What every soldier shares |
| `Source/ProjectWorldside/PWSoldiers` | The Compact rifleman and the Brood Warrior: looks, speed, weapon |
| `Source/ProjectWorldside/PWBattlefield` | The battle map, its bases and spawn spots |
| `Source/ProjectWorldside/PWCapturePoint` | One base |
| `Source/ProjectWorldside/PWCaptureRules.h` | The rules and times for taking a base |
| `Source/ProjectWorldside/PWBaseEnergyComponent` | The energy of one base |
| `Source/ProjectWorldside/PWEnergyRules.h` | What costs a base energy, and when its power fails |
| `Source/ProjectWorldside/PWSupplyVehicle` | Loading and unloading energy |
| `Source/ProjectWorldside/PWUseComponent` | Holding E at a console |
| `Source/ProjectWorldside/PWMovementComponent` | Walking, crouching and sprinting speeds |
| `Source/ProjectWorldside/PWHealthComponent` | Health, for anything that can be shot |
| `Source/ProjectWorldside/PWWeaponComponent` | What every weapon shares: firing, server checks, reloading, recoil |
| `Source/ProjectWorldside/PWRifleComponent` | The rifle |
| `Source/ProjectWorldside/PWSpineLauncherComponent` | The Brood's spines |
| `Source/ProjectWorldside/PWVehicle` | What every vehicle shares: seats, movement, guns, damage |
| `Source/ProjectWorldside/PWVehicles` | The tank, gunship, siege beast and Wyrm: numbers and looks |
| `Source/ProjectWorldside/PWVehicleMath.h` | How vehicles speed up, turn and fly |
| `Source/ProjectWorldside/PWVehiclePad` | Where vehicles appear |
| `Source/ProjectWorldside/PWRiderComponent` | Steering and firing from inside, and its lag handling |
| `Source/ProjectWorldside/PWBotDriving.cpp` | How bots drive, fly and shoot from vehicles |
| `Source/ProjectWorldside/PWHitRewindSubsystem` | Remembers where soldiers and vehicles were, and decides what a bullet hit |
| `Source/ProjectWorldside/PWShotMath.h` | The position history and the ammo and fire rate rules |
| `Source/ProjectWorldside/PWHUD` | Crosshair, health, ammo and death message |
| `Source/ProjectWorldside/PWPlayerController` | Keyboard and mouse controls |
| `Source/ProjectWorldside/PWBotBrain` | How bots play |
| `Source/ProjectWorldside/PWBotController` | Bots on the server, which fill out both sides |
| `Source/ProjectWorldside/PWBotSubsystem` | Test bots that join over the network, turned on with `-PWBot` |
| `Source/ProjectWorldside/PWTestArena` | The small arena for shoot tests, turned on with `-PWArena` |
| `Content/` | Maps and art. Git LFS stores these files |
| `Scripts/` | Build, play, tests and server packaging |

Maps and other Unreal assets can't be merged, so only one person should change an asset at a time.
