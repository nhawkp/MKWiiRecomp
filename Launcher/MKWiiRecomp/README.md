# MKWiiRecomp for Windows

Extract the complete Windows x64 ZIP into a writable folder with about 20 GB free during setup. Run `MKWiiRecomp.exe` and choose your own clean NTSC-U (`RMCE01`) Mario Kart Wii image. ISO, GCM, GCZ, CISO, WBFS, WIA and RVZ are supported. Setup validates the disc ID and uses the included WiiCompiled 0.9.6 toolchain to extract, translate and compile the base game locally. The game starts after a successful build. Subsequent launches use that build, even with the original image disconnected.

## Launch from any front end

Double-click `MKWiiRecomp.exe` or point your front end at that same executable. No arguments are needed. The first run opens setup. Later runs use the local build, updating it when needed. The launcher stays running until the game exits.

In LaunchBox or Big Box, add the executable as a Windows game with the emulator option turned off. A cabinet can optionally pass `--play` to exit with an error if setup is incomplete. Any front end can use this switch.

## In-game menu

Choose **Play** on the left to enter the game. The bottom banner shows your current keyboard and controller shortcuts. During play, press **F10**, click both sticks together (**L3 + R3**), or right-click to open the toolbar. Choose **Graphics**, **Audio**, or **Controls** to change settings, or **Resume** to return to play.

In **Controls → Settings shortcut**, choose the keyboard or controller binding, then press your preferred key, controller button, or trigger. **Escape** or **Cancel** keeps the old binding. **Default** restores that device's original shortcut. In **Graphics → Menu opacity**, adjust the buttons, dialogs, and settings backgrounds. These choices travel with your private profile. Launch with `--menu` to focus the title rail or `--play` to skip it.

**Trick button.** In **Controls**, select the player with the gamepad, choose **Trick button → Assign button**, then press a spare button or pull a trigger on that gamepad. During a race, tap it at the lip of a ramp to request an upward trick. Release it before the next jump. The same input can start a wheelie on a bike. The game decides when either move is possible. This works with motionless controllers and with **Shake to trick** switched off. The D-pad and physical motion controls remain available for directional tricks.

Each player's extra binding starts unassigned. Select its current name to change it, choose **Clear mapping** to remove it, or press Escape to cancel. The setting travels in the portable profile's `UserData/Config.toml`, under `[controller]` as `trick_button_1` through `trick_button_4`. For example, `trick_button_1 = "left_shoulder"` assigns Player 1's left bumper. Choose a spare input since its existing game assignment will also work.

Both the entry point and the locally compiled game are named `MKWiiRecomp.exe`. Give your front end the one next to this README.

## Updating an existing copy

Close the game and extract the complete new ZIP over the same folder, or update the existing entry in Quiver. Keep `OfflineData`. If 0.4.1 is asking for the disc, close that window and update directly to 0.4.2. You can also upgrade straight from 0.4.0.

On first launch, the updater checks the installed disc ID, file table and both game code hashes against the new package. A valid installation rebuilds automatically and starts the game. This can take a few minutes. If you cancel, reopen the app to try again. If the build stops, **Open log** shows details and **Retry update** starts another attempt.

First-time setup, a restore with only your profile, or missing or invalid game files still require your RMCE01 disc. Use `--setup` for manual disc repair. Use `--update` to refresh an existing installation without opening the game. The `--play` option also updates an existing build when needed and skips the title menu. Both commands exit with an error if setup requires a disc.

## Windows handhelds

The game uses the controller that Windows exposes. Start with the handheld in its gamepad mode. You can tap **Controls** on the title menu to check which device is assigned to **Player 1**.

| Handheld | What to check |
| --- | --- |
| Lenovo Legion Go 8APU1 | Slide the right controller's FPS switch to **OFF**. Attach both controllers or detach both for a single XInput pad. Detaching only one puts the pair in dual DirectInput mode. Check controller firmware in Legion Space with both controllers attached. [Lenovo guide](https://download.lenovo.com/pccbbs/pubs/legion_go_8apu1/user_guide/en/index.html) · [Controller settings](https://support.lenovo.com/us/en/solutions/ht515677-introduction-to-legion-go-8apu1) |
| ASUS ROG Ally / Ally X | In Command Center, enable **Embedded Controller** and select **Gamepad Mode** for the built-in controls. [ASUS support](https://rog.asus.com/support/faq/1050046/) |
| MSI Claw | Open **Quick Settings → Control Mode → GamePad Mode**. [MSI guide](https://us.msi.com/Handheld/Claw-Guide) |

If the game detects a single pad on a new profile, it uses Player 1 even if Windows assigned a higher slot. Saved player choices take priority. If **Player 1** shows **None**, **Keyboard and mouse**, or a different device, open the list and select your controller. It may be named **XInput Controller** or **Windows XInput**.

When SDL finds no gamepads, MKWiiRecomp checks all four Windows XInput slots automatically. If the device appears but does not respond, try **Controls → Use Windows Raw Input** and restart the game. Recheck Player 1 because Windows may give the device a different name. To revert, clear the checkbox and restart. With the game closed you can also set `windows_raw_input = false` under `[controller]` in `OfflineData/UserData/Config.toml`.

If input still fails, check whether the buttons respond in the Windows game controller panel (`joy.cpl`). Include the handheld model, controller mode, Player 1 device name, and whether the title menu or the race responds when reporting a problem. For a Legion Go, include the controller firmware versions shown in Legion Space.

## Quiver updates and recovery

1. Close the game, update the same entry in Quiver and choose **Play**. Setup keeps the profile in `OfflineData\UserData`.
2. In Quiver's **Saves** tab, use **Choose folder** to select that entire `UserData` folder and then **Back up now**. Older automatic detections can point to build files or miss settings. The folder for catalog maintainers is `app/OfflineData/UserData` on Windows.
3. When switching from a GitHub entry to the catalog, keep the original installed until you verify your license and times. A new `MarioKartWii-MKWiiRecomp` installation looks for the sibling `MKWiiRecomp` Quiver installation in the same apps folder. It copies the profile once. Changes in the two copies are independent.

Quiver installations marked with `.quiver-version` keep a recovery ZIP outside the installation. The launcher checks for changes before setup and play, after a successful rebuild and after a normal game exit. It keeps the current and previous copies under `%LOCALAPPDATA%\MKWiiRecomp\Quiver\<installation ID>`. Each ID is tied to one install path. Copies contain the private NAND, settings and mappings. Generated caches, logs, replacement textures and build files stay out. These copies stay on this PC after uninstall. Standalone copies remain portable.

If `UserData` is missing, the launcher restores the matching `Profile.zip` first. A fresh catalog installation then checks the sibling GitHub profile or its recovery ZIP if needed. The launcher never merges profiles or replaces an existing `UserData` folder, including one restored through Quiver. A new Quiver setup stores its generated game in `OfflineData\Build` so Quiver can skip it during save discovery. Existing `OfflineData\Install` builds stay in place.

**Before uninstalling a version older than 0.4.1 or changing libraries**, close the game and copy `OfflineData\UserData` somewhere safe. A new release cannot recover a profile that was already deleted without a backup. For manual recovery, close the game, move any current `UserData` folder somewhere safe, then copy the saved folder back or extract `Profile.zip` or `Previous.zip` directly into `OfflineData\UserData`. Check that `Config.toml` and `NAND` are inside that folder. Run setup again if the build location changed. Keep backups private.

## Saves and troubleshooting

The app owns the `OfflineData` folder alongside its executable. Its portable marker keeps configuration and the runtime's managed NAND under `OfflineData\UserData`. For RMCE01 the game writes `OfflineData\UserData\NAND\title\00010004\524d4345\data\rksys.dat`. Back up the entire `OfflineData\UserData` folder to retain the profile. Close the game before moving the complete app folder. After an interrupted build, reopen the launcher. If setup still needs the disc, it will ask for it. To repair a damaged install, run `MKWiiRecomp.exe --setup`. Rebuilds keep the private NAND. Launcher logs are under `OfflineData\LauncherLogs`, and game logs are under `OfflineData\UserData\Logs`.

## Build the Windows package

From this folder in a WiiCompiled checkout with the .NET 8 SDK and a Windows x64 environment, run `./Package.ps1`. The script verifies the pinned upstream setup by SHA-256, builds the Windows installer host and launcher from this checkout, and bundles the upstream toolkit with the fork's runtime changes. It validates the embedded inventory and creates `dist\MKWiiRecomp-win-x64.zip`. To reuse a downloaded copy, run `./Package.ps1 -SetupFile 'F:\Downloads\WiiCompiled-Setup.exe'`. Only the packaging machine needs the SDK. Disc images, extracted game assets, native game executables generated from a disc, and user profiles do not belong in the distribution.

## Race and save acceptance test

On a fresh Windows 10/11 x64 PC with a supported GPU and neither Dolphin nor Wheel Wizard installed, extract the ZIP into an empty writable folder. Before opening the game, open PowerShell in that folder and run the included test.

```powershell
.\Tools\Test-OfflineRace.ps1 -AppDirectory .
```

Choose your own RMCE01 disc, finish a Luigi Circuit Time Trial, note the time, and exit the game. The script checks the private save and relaunches the same executable. Open the same license and read the best time back from the game. The test compares the two times, checks the save headers, and verifies that the second launch reused the original build. It writes the result under `OfflineData\LauncherLogs`.

## Source and credits

MKWiiRecomp is an independently maintained GPL v3 fork. Patchzyy and the WiiCompiled contributors wrote the PowerPC translator, runtime and toolchain. This fork supplies the Windows launcher, native menu and project mark. Each release tag identifies the source used to build that version. The package includes the license texts under `Licenses`. [MKWiiRecomp source](https://github.com/nhawkp/MKWiiRecomp) · [Third-party credits](https://github.com/nhawkp/MKWiiRecomp/blob/main/THIRD-PARTY-NOTICES.md) · [Upstream WiiCompiled 0.9.6](https://github.com/patchzyy/Wiicompiled/releases/tag/v0.9.6)
