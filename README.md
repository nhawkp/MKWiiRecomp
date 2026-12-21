<p align="center"><img src="Launcher/MKWiiRecomp/Brand/MKWiiRecomp.png" alt="MKWiiRecomp racing-line logo" width="112" height="112"></p>

# MKWiiRecomp

**[Download MKWiiRecomp for Windows (x64)](https://github.com/nhawkp/MKWiiRecomp/releases/latest/download/MKWiiRecomp-win-x64.zip)** · [Release notes and source](https://github.com/nhawkp/MKWiiRecomp/releases/latest)

MKWiiRecomp turns your own North American Mario Kart Wii disc into a native Windows game. Open `MKWiiRecomp.exe`, choose the disc image once, and the app builds the game on your PC. Open the same executable next time to go straight to the game. You can also add it to Steam, LaunchBox, Big Box, or another front end as a Windows application.

This is an independently maintained fork of **WiiCompiled by patchzyy and contributors**. Their PowerPC translator, C++ runtime and local toolchain make the native game possible. This fork adds a standalone Windows setup, an isolated offline profile, and a controller-accessible in-game menu. [Upstream project](https://github.com/patchzyy/Wiicompiled) · [Upstream credits](https://github.com/patchzyy/Wiicompiled/blob/v0.9.6/README.md#credits)

## First run

1. Extract `MKWiiRecomp-win-x64.zip` to a writable folder.
2. Open `MKWiiRecomp.exe` and choose your own clean NTSC-U disc image (`RMCE01`). Setup accepts ISO, WBFS, RVZ, GCM, GCZ, CISO and WIA. Allow about 20 GB of free space during the build.
3. When setup finishes, the game starts. Keep the app folder together. The original disc image can be disconnected for subsequent launches.

The package includes the build tools. Offline play creates its own writable NAND under `OfflineData/UserData`. Dolphin, Wheel Wizard and an imported NAND are optional to your wider setup and are unnecessary for this app. To back up your license, records and ghosts, close the game and copy the entire `OfflineData/UserData` folder.

## Updating with Quiver Launcher

**Update the existing entry in Quiver and press Play.** Starting with 0.4.2, MKWiiRecomp checks the game files already on your PC and rebuilds automatically when needed. The first launch after an update can take a few minutes. Your licenses, times, ghosts, settings and controller mappings stay in `OfflineData/UserData`.

You can update directly from 0.4.0. If 0.4.1 is waiting for a disc, close that window and install 0.4.2 over the same folder. For standalone installs, extract the complete new ZIP over the existing copy. Keep `OfflineData` in place.

A new install, a restore containing only saves, or missing or invalid game files still require your own RMCE01 disc. If the update stops for another reason, open the log, correct the problem and choose **Retry update**.

Starting with 0.4.1, Quiver installs also keep a local recovery copy outside the app folder. A first install from the catalog can copy a profile from Quiver's older GitHub entry in the same library. An existing destination profile always takes priority. **Before removing an older version**, back up `OfflineData/UserData` yourself. Earlier builds did not make this recovery copy.

In Quiver's **Saves** tab, use **Choose folder** to select `OfflineData/UserData` and then **Back up now**. Check the folder if Quiver previously found build files instead. [Recovery instructions and limitations](Launcher/MKWiiRecomp/README.md#quiver-updates-and-recovery)

## Game settings

The title sequence plays behind a full-height, clear navigation rail. The bottom of the screen shows your current shortcuts until you choose **Play**. During play, the shortcuts open a top toolbar. **Graphics**, **Audio**, and **Controls** each open a full-size settings page.

Menu text follows the window's pixel density. **Internal resolution** adjusts the game picture independently. The title and intro use the game's original aspect ratio on wider or taller displays.

| Input | Default shortcut | Navigation |
| --- | --- | --- |
| Mouse | Right-click during play to open the toolbar | Click a title menu button, **Back**, or **Resume** |
| Keyboard | **F10** | Use Tab or the arrows, Enter to select, and Escape to go back |
| SDL gamepad | Hold one stick click and press the other (**L3 + R3**) | Use the D-pad or left stick, the bottom face button to select, and the right face button to go back |

In **Controls → Settings shortcut**, select the keyboard or controller binding and press the new input. Controllers can use a single button or trigger. **Default** restores that input's original shortcut. In **Graphics → Menu opacity**, adjust the button and panel backgrounds from 0% to 100%. The title rail stays clear at every setting. Both preferences are saved with the portable profile.

To trick with a regular gamepad, open **Controls**, select your player, and choose **Trick button → Assign button**. Press a spare controller button or pull a trigger, then tap it as you leave a ramp. Each press acts like one upward Wii Remote flick. It also works for bike wheelies. The extra binding starts unassigned and is saved separately for each player. Your D-pad still handles directional tricks.

A shortcut can use `--menu` to start with the title menu focused. For a direct cabinet launch, `--play` skips the title overlay and requires a completed setup. All modes use the same executable and saves. [Windows setup, recovery and build details](Launcher/MKWiiRecomp/README.md)

## Windows handhelds

Select Gamepad mode before starting. On the original Legion Go, switch FPS off and keep both controllers attached or both detached. In **Controls**, check the device shown for **Player 1**. If the pad appears but its buttons do nothing, try **Use Windows Raw Input**, then close and reopen the game. [Handheld setup and troubleshooting](Launcher/MKWiiRecomp/README.md#windows-handhelds)

## What is distributed

The public package contains the launcher, build tools, runtime sources and third-party notices. The North American game executable and game assets are produced from the player's disc on their own PC. Disc images, extracted Nintendo data, keys, player saves and disc-derived binaries belong outside the repository, release packages and issue attachments. The packaging job starts from a pinned public WiiCompiled toolkit and checks both its embedded payload and the final ZIP.

## Credits and license

- **patchzyy and the WiiCompiled contributors** developed the recompilation and runtime foundation. **inkwreck** created the original WiiCompiled logo. MKWiiRecomp uses a separate project mark. [WiiCompiled 0.9.6](https://github.com/patchzyy/Wiicompiled/releases/tag/v0.9.6)
- **Aurora** provides the window, input and graphics integration. **Dawn** provides the WebGPU implementation. The **Dolphin Emulator** project supplied hardware reference work and the documented open-source bootstrap and audio data. [Aurora](https://github.com/encounter/aurora) · [Dawn](https://dawn.googlesource.com/dawn) · [Dolphin](https://github.com/dolphin-emu/dolphin)
- **TwilitRealm’s Dusklight** inspired the first-run experience. **Wheel Wizard** and **ZPL’s Retro Rewind** are independent projects described in the upstream documentation. This fork currently targets the offline base game. [Dusklight](https://github.com/TwilitRealm/dusklight) · [Wheel Wizard](https://github.com/TeamWheelWizard/WheelWizard) · [Retro Rewind](https://wiki.tockdom.com/wiki/Retro_Rewind)

The Windows launcher, runtime menu and branding were introduced in this fork in December 2026. The project continues under the GNU General Public License v3, without warranty. Bundled components retain their respective copyright notices and licenses. Mario Kart Wii is a Nintendo trademark. Direct fork support and contributions to MKWiiRecomp. [License](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.md) · [Contributing](CONTRIBUTING.md)
