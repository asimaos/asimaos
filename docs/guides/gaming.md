# Gaming

Asima OS has what games need already in the system, switched on for everyone: the graphics drivers
(NVIDIA's included, signed for Secure Boot), a CPU scheduler made for games, GameMode, the kernel's
fast synchronisation for Windows games (NTSYNC), and support for controllers of every kind.
**Asima Gaming** puts the controls in one place.

## Getting games

| App | For | Where |
| --- | --- | --- |
| **Steam** | Steam's games, and Windows games through Proton | Asima Setup → Gaming, or Asima App Center |
| **Heroic Games Launcher** | Epic, GOG and Amazon games | Asima Setup → Gaming |
| **Lutris** | Every game in one library, emulators too | Asima Setup → Gaming |
| **Faugus Launcher** | Other Windows games and programs, with Proton | Asima Setup → Windows programs |

They all come from Flathub. Asima Setup's Gaming area also has ProtonUp-Qt (other Proton
versions), Discord, OBS Studio, Prism Launcher (Minecraft) and RetroArch.

## Asima Gaming

| Page | What you can do |
| --- | --- |
| **Gaming** | The power mode; the CPU scheduler (the gaming one, LAVD, is on from the start); GameMode and NTSYNC at a glance; the graphics cards; game mode |
| **Game profiles** | A power mode and a scheduler for one Steam game, on only while it runs |
| **Controllers** | Every controller with its connection, driver and battery; a live test of every button and stick; the controller as a mouse on the desktop; rumble strength |
| **Handheld** (handhelds only) | The power limit, the screen's refresh rate, FSR for Steam games, the fan, and how the built-in controls appear to games |

## Game mode

Game mode is Steam's full-screen interface on the whole screen, like a games console, running in
gamescope as on SteamOS. It needs Steam.

- **Switch to game mode** (Asima Gaming → Gaming): you are signed out of the desktop and Steam
  fills the screen. Save your work first: open apps close. In Steam, **Power → Switch to Desktop**
  brings you back.
- **Start in game mode** (handhelds): the device goes straight into Steam when it is switched on,
  without signing in. Anyone who turns it on can play and use your Steam account; the disk's
  passphrase or TPM unlock still protect your files.

## Controllers

Xbox, PlayStation, Nintendo Switch and most other controllers work by cable, Bluetooth or their
receivers, XInput and DirectInput alike. **Racing wheels** from Logitech, Thrustmaster and Fanatec
have force-feedback drivers in the system; Sony's **DualSense** settings (LEDs, rumble, adaptive
triggers) can be changed with `dualsensectl`. The **Xbox Wireless Adapter** needs a firmware file
from Microsoft: Asima Gaming → Controllers offers to download it. A controller no driver takes is
listed with its ID, so you can ask for help with it.

**The controller as a mouse** works on the desktop: the right stick moves the pointer, the triggers
click, the left stick scrolls, A is Enter and B is Esc. It pauses by itself while Steam or a game
runs.

## Handhelds

On handhelds (ASUS ROG Ally, Lenovo Legion Go, GPD, AYANEO, MSI Claw and others), Asima Gaming adds
the **Handheld** page: power limit presets, the refresh rate of the built-in screen, FSR, the fan
(where the device allows it), and whether the built-in controls appear as a Steam Deck controller
(back buttons, quick-access button and gyro in Steam Input), an Xbox Elite controller or a
DualSense Edge.

## Laptops with two graphics cards

Games and Steam start on the more powerful card; the desktop stays on the efficient one, and the
powerful card sleeps when nothing uses it.

## Tips

- **Frame limit, FSR and per-game settings** in game mode are in Steam's quick-access menu →
  Performance.
- **An overlay with frame times** (MangoHud) is GOverlay's job: it is on Flathub.
- **Disk space**: Steam and Heroic move games between disks themselves; Asima OS Manager → Disk use
  shows what takes room.
