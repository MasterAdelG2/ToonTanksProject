# Tankyard

A top-down tank battle for Android phones. Up to ten tanks: battle royale, against the clock or an arms race through all tanks, alone or in two teams.
Play on the same Wi-Fi or a phone's hotspot, online, or alone against bots. Unreal Engine 5.9.

## Playing

| | Touch | Keyboard | Gamepad |
|---|---|---|---|
| Drive in any direction | joystick, left side | W A S D | left stick |
| Aim | aim stick, right side: point where the gun should go | hold the aim stick with the mouse, or Q / E, ← / → | right stick |
| Fire | push the aim stick to its red edge | Space or ↑ | right trigger |
| Quick shot at the closest enemy | tap the aim stick | | |
| Active ability | the round button next to the aim stick | F | left trigger |
| Map: where you are, and with a radar all the others | MAP, top right | M | Back / View |
| Zoom: normal, far, close | ZOOM, top right | Z | D-pad up |
| View along the gun (a try-out) | FPS, top right. ZOOM then changes between the turret and a camera behind the tank | V | press the right stick |
| Menu | button, top right | Esc | Start |

The gun turns as fast as its tank can. The aim stick only fires once the barrel points there, so no shell is wasted.
A quick flick to the red edge fires one shot that way as soon as the gun has turned.
**Turn bar:** the FPS view has a bar instead of the stick. Left and right turn, down fires, a tap fires one shot straight on. OPTIONS can bring the stick back.
**Aim help:** an enemy close to where you aim gets a white ring, and the gun aims ahead of it. Walls, smoke and disguises still protect.
The dots on the ground show where the next shell goes. OPTIONS can change the size and the sensitivity of the aim stick, switch the help off, and bring back the two gun buttons with FIRE:
there, tap for a small nudge, hold to swing, or hold FIRE and slide sideways.
Opening the menu pauses PRACTICE. In a match with other people the fight goes on.

**Lobby:** pick one of ten tanks, a colour nobody else has, and a camouflage pattern. Drag the tank to turn it around.
The host picks the arena, the number of bots, how strong they are (EASY, NORMAL, HARD), and under the button with the name of the mode the MATCH SETTINGS. In a team match everybody can change sides; bots even it out.

| Mode | Who wins |
|---|---|
| **BATTLE ROYALE** | everyone for themselves, one life each, the last tank standing. The arena shrinks |
| **TEAM BATTLE ROYALE** | two teams, one life each, the last team standing. The arena shrinks |
| **FREE FOR ALL** | everyone for themselves for 3, 4 or 5 minutes. Destroyed tanks come back after 1, 3, 5 or 10 seconds, as the host likes. The most points win: 100 for destroying a tank, and up to 50 for the damage before that. The arena does not shrink |
| **TEAM DEATHMATCH** | two teams, otherwise like a free for all. The points of a team count together |
| **ARMS RACE** | everyone for themselves, no clock. Everybody starts in a random tank, whatever they chose in the lobby. Whoever destroys a tank changes at once, on the spot, into a random one they have not had in this round: whole, loaded, and with its own ability. After a knock-out you come back in the same tank and keep your progress. The first to destroy a tank with each of the ten wins. The arena does not shrink |

**Starting fuel and ammo** works in every mode: LOW is 35% of what a tank can carry, MID 65%, and HIGH is full. A tank that comes back gets the same again.

**Limits:** every tank has its own amount of **health**, **fuel** and **ammo**. An empty fuel tank only crawls, an empty gun stays silent.

**Pickups** appear at random places: **fuel**, **health**, **ammo**, **speed**, **shield**, **radar** (the only way to see where the others
are: for 15 seconds arrows point at them, and the map shows them all) and **damage** (stronger shells that also break blocks). What the tanks are running out of comes up more often.

**The arena:** from a hill, shells fly 40% further over lower ground. Crates and cracked walls can be shot to pieces by strong guns.
After 100 seconds the arena starts to shrink, so the last two tanks cannot hide from each other.

**Tanks** differ in speed, size, damage, range, fire rate, gun turning speed and shell speed. Each one has a passive ability that always
works, and an active one with a button that has to recover after use:

| Tank | Passive | Active |
|---|---|---|
| Ranger | **Scout**: sees mines and clears them, sees through disguises nearby | **EMP**: stuns all enemies around it |
| Dash | **Amphibious**: drives on water | **Smoke**: hides everybody in it while it drives away |
| Goliath | **Crusher**: flattens light tanks (Dash, Hornet) and trees | **Trench**: digs in, cannot drive, takes a quarter of the damage. Press again to leave |
| Longshot | **Piercing shells**: go through three tanks and hit a fourth | **Disguise**: looks like a tree or a crate while it stands still and holds its fire |
| Hornet | **Mini-gun**: never reloads, but overheats | **Overdrive**: insane fire rate without overheating |
| Scatter | **Salvage**: gets health, fuel and ammo from every tank it destroys | **Flames**: set tanks on fire, and they keep burning |
| Boomer | **Exploding shells**: hurt everything inside the orange ring | **Artillery**: tap anywhere on the map and shells rain down there |
| Gemini | **Self-repair**: while nobody hits it | **Mines**: enemies cannot see them |
| Ricochet | **Bouncing shells**: jump off two walls, the dots show where to | **Reflector**: throws shells back |
| Dozer | **Crusher**, and pushes through crates and cracked walls | **Charge**: a short sprint that rams and stuns tanks, and breaks blocks |

**Local Wi-Fi:** one phone taps LOCAL WI-FI > HOST A MATCH, the others see it under *Matches near you*. No internet needed;
a phone's hotspot works. If a network hides phones from each other, type the address shown in the host's lobby.
Everyone needs the same version of the game. Matches of an older or newer one are not shown.

## Trying it on a PC

Open `Tankyard.uproject` and press Play. PRACTICE starts a match against bots.
For two players on one PC set *Number of Players* to 2 in the Play menu; one hosts on LOCAL WI-FI, the other joins.

## Building for Android

Needs the Android SDK and NDK that UE 5.9 asks for, and a JDK Gradle 8.13 can run on (17 to 23; JDK 21 is fine, the JDK 25 inside
newer Android Studio versions is not).

    Tools\package_android.ps1                  APK for phones, in Saved\Android
    Tools\package_android.ps1 -Shipping        what you would give to other people
    Tools\package_android.ps1 -Emulator        APK for the Android emulator

Unreal crashes the emulator's own graphics driver, so start it with software graphics: `emulator -avd <name> -gpu lavapipe`.
It is slow, but fine for checking menus and touch. Judge speed on a real phone.

For Google Play, put your keystore in `Build/Android` and turn on *For Distribution* in Project Settings > Packaging.
Unreal keeps the keystore passwords as plain text in `Config/DefaultEngine.ini`. Take those lines out before you commit or share that file.

## Online play: Epic Online Services

The game is registered as the product **Tankyard** of the organisation **Screamers** at <https://dev.epicgames.com/portal>.
It has a client policy `ToonTanksPlayers` (type *Peer2Peer*) and a client `ToonTanksGame` that uses it.
Its IDs are in `Config/DefaultEngine.ini` under `[EOSSDK.Platform.Tankyard]`.

The **Client Secret** has to be there too. It is like a password, so do not commit or share that file with it. To put it in
(also on another PC, or after making a new one): open *Product Settings > SDK Download & Credentials* in the portal, press the
copy icon next to *Client Secret*, then run

    Tools\set_eos_secret.ps1

Without it the ONLINE page says that online play is not set up, and everything else works.
If signing in, hosting or joining is refused, switch the policy to *Custom* and allow Connect, Lobbies and P2P.

Players do not need an Epic account: the game signs in with an anonymous Device ID. It also renews that sign-in, which ends after an hour.

Two copies on one PC are the same player for Epic, and a player does not see their own match. So start the second one with
`-ToonNewDevice`: host with Play in the editor, then open a second game that joins:

    UnrealEditor.exe Tankyard.uproject -game -windowed -ResX=1280 -ResY=720 -ToonNewDevice -ToonNoSave -ToonProfile=Player2

`Tools\test_multiplayer.ps1 -Online` lets two copies play a whole round over Epic by themselves.

**Switching to another app.** Practice pauses. In a match with others, the phone tells them, and they wait up to two minutes (`AwaySeconds` in `ToonPlayerController.cpp`): while a guest is away the match goes on, while the host is away it stands still. On Android, `Source/Tankyard/Android/java/ToonAwayService.java` keeps the connection alive meanwhile.

## Title image, icon and start screens

    Tools\build_brand.ps1

photographs the game's own models and makes everything from that: the picture while Unreal and the game start (`Content/Splash`), the
loading screen and the logo in the menu (`Content/Tankyard/UI/Brand`), the start picture and icon on phones (`Build/Android/res`), the
Windows icon (`Build/Windows`), and big versions for a store page or a video in `Marketing`.
Who stands where is in `Tools/Unreal/render_brand.py`, the logo in `Tools/Art/Brand.cs`, the layout in `Tools/Art/brand.ps1`.

## Changing the game

| To change | Edit |
|---|---|
| Everything about a tank: its limits, its `Passive` and `Active` ability, and how long the active one has to recover (`Cooldown`) | `Content/Tankyard/Data/DT_Tanks` |
| How strong each ability is: radius, seconds, damage | Project Settings > Game > Tankyard |
| An arena, or add one | `Content/Tankyard/Data/DT_Arenas`, drawn as text: `#` wall, `B` cracked wall, `C` crate, `T` tree (crushers flatten it), `R` rock, `~` water, `S` start (at least 10). `Heights` is a second drawing of the same size: `1` hill, `2` high hill. The lobby picture is painted from it |
| Aim help, how fast and how grippy all tanks drive, boost strength, number of pickups, high ground, crushing, shrinking arena | Project Settings > Game > Tankyard |
| Points in a free for all and a team deathmatch | Project Settings > Game > Tankyard > Points |
| How much LOW and MID fuel and ammo are | Project Settings > Game > Tankyard > Match |
| Player colours and camouflage patterns | `UToonData::PlayerColor` in `Core/ToonData.cpp`, `Tools/Art/textures.py` |
| Colours and fonts of the menus | `Source/Tankyard/UI/ToonStyle.h` |
| The 3D models, icons and sounds | `Tools/Art`, `Tools/Audio`, then `Tools\build_content.ps1` |

`Tools\build_content.ps1` also refills both tables from `Tools/Data/*.json`. If you edited the tables in the editor, run it with
`-Steps meshes` (or whatever you need) so your numbers are not overwritten.

## Testing

    Tools\test_rules.ps1                         arenas, tanks, every ability, teams, pickups, LAN packets, missing assets
    Tools\test_multiplayer.ps1 -Clients 2        a host and two clients play a full round over the network
    Tools\test_multiplayer.ps1 -Teams            the same as two teams
    Tools\test_multiplayer.ps1 -FreeForAll       the same as a short free for all, or -TeamDeathmatch or -ArmsRace. -Resources low starts with little fuel and ammo
    Tools\test_multiplayer.ps1 -Lag 60 -Loss 2   the same on a bad connection
    Tools\test_multiplayer.ps1 -Online           the same over Epic Online Services
    Tools\test_multiplayer.ps1 -Away Host        the host (or Guest1) is in another app for 40 seconds, and the match has to survive it
    Tools\test_touch.ps1                         plays with simulated fingers on the real screen controls, also with -Buttons and -LeftHanded
    Tools\test_balance.ps1                       ten bots fight 50 quick rounds: round length, wins per tank
    Tools\test_balance.ps1 -Duels                every tank against every other one, one against one

## Where things are

    Source/Tankyard/Core     settings, data tables, saved profile
                     Tank     the tank, its movement and shells, abilities, mines, smoke, artillery
                     Arena    text layout to battlefield and lobby picture, pickups, menu showroom
                     Game     match rules, teams, player, bots, camera
                     Online   LAN discovery, Epic Online Services
                     UI       menu, lobby, HUD, touch controls
                     FX       smoke, explosions, damage numbers
                     Tests    automated rule tests

All models, icons and sounds are generated by the scripts in `Tools`, so there is nothing to license.
