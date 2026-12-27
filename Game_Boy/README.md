# Game Boy Emulator

A C++17 emulator for the original Game Boy. The Windows x64 application includes a game library, local two-player link play, ten save slots per game, a screenshot gallery and a virtual Game Boy Printer.

[Quick start](docs/QuickStart.txt) · [Build from source](#build-from-source) · [Architecture](docs/Architecture.md) · [Development history](docs/Development.md)

## Play a game

1. Extract the Windows ZIP and open `GameBoyEmulator.exe`. If you have the source code, [build the executable](#build-from-source) first.
2. Press **F1** to open your own `.gb` or original Game Boy-compatible `.gbc` file. You can also put games in a `roms` folder beside the executable and press **F5** in the library.
3. Click a game or select it with the arrow keys and press **Enter**. Recently played games appear first. The rest are sorted alphabetically.
4. Press **Esc** or close the game window to return to the library after confirmation. Closing the library exits the application.

The built-in startup mode works without external firmware. **Settings → Game startup** lets you select a 256-byte original Game Boy boot ROM for the current application session. Games and firmware are supplied by the player.

## Windows controls

| Action | Default keys |
| --- | --- |
| Move | Arrow keys or WASD |
| A / B | Z / X |
| Select / Start | Shift / Enter |
| Pause or resume | Space |
| Advance one frame while paused | Period (.) |
| Open game | F1 |
| Open or close Player 2 | F2 |
| Connect or disconnect the link cable | F3 |
| Settings and key bindings | F4 |
| Fast-forward during play | F5 |
| Save / load a state | F6 / F7 |
| Game startup | F8 |
| Virtual printer | F9 |
| Mute / adjust volume | F10 / + or − |
| Full screen | F11 |
| Take a screenshot / open Gallery | F12 / Ctrl+G |

In **Settings**, choose hold or toggle for fast-forward and select 2×, 3× or 4×. Actual speed depends on the computer and game. The FPS counter counts frames processed by the emulator, so it can exceed the monitor’s refresh rate.

## Save and restore progress

**Battery save.** Use the game's own save command when the cartridge supports it. Each game has one battery save.

**Save states.** Press **F6** and choose one of ten slots. Use **F7** to restore a snapshot. Loading an older snapshot can affect subsequent in-game saves. Keep a separate slot before experimenting.

To back up your progress, close the application and copy `%LOCALAPPDATA%\GameBoyEmulator`. This folder contains settings, the recent games list, `states` and `screenshots`. When upgrading from an older build, launch the new executable from the old Debug or Release folder once to import missing saves and settings. Existing files are preserved.

## Play with a second session

Press **F2** to open the second game. Press **F3** to connect the cable before starting the game's link activity. The games must support compatible link modes.

| Player | Move | A / B | Select / Start |
| --- | --- | --- | --- |
| 1 | WASD | Z / X | F / R |
| 2 | IJKL | N / M | Shift / Enter |

When both players run the same ROM, they share ten slots and one battery save. Each player has separate live memory. **The last battery write wins.** Choose a player and a different slot for each session to keep separate snapshots. Finish trades before restoring a state, since loading one player disconnects the cable.

## Screenshots and printing

Click **Screenshot** or press **F12**, even while paused. Each screen is saved as a 160 × 144 bitmap under its game. Open **Gallery** from the library or during play, select a game and open a thumbnail. Browsing pauses play. Use **Ctrl+G** to return.

| Game library | Screenshot gallery |
| --- | --- |
| ![Choose a game](docs/images/library.png) | ![Browse screenshots by game](docs/images/gallery.png) |

For games with printer support, close Player 2 and press **F9** to use the virtual printer, preview a print or export a bitmap.

## Build from source

On Windows x64, install CMake 3.18 or newer and Visual Studio with the Desktop development with C++ workload and a Windows SDK. Run PowerShell from the repository root.

```powershell
Set-Location Game_Boy
cmake -S . -B build -A x64
cmake --build build --config Release --target GameBoyEmulator
.\build\Release\GameBoyEmulator.exe
```

If you are already in `Game_Boy`, skip the first line. Close the emulator before rebuilding. Use Release for gameplay. For debugging, replace `Release` with `Debug` in the build command and executable path.

To create the Windows ZIP after building Release, run the following from `Game_Boy`.

```powershell
cpack --config build/CPackConfig.cmake -C Release -B build
```

The native Windows build needs no SDL installation. CMake also offers a separate `GameBoyPortable` target when it finds SDL2 development files (2.0.12 or newer). The controls and library described here apply to the native Windows application.

## Compatibility and validation

Game Boy Color-only titles and some special cartridges are unsupported. Link play is local to one computer. The virtual printer exports images to disk.

The version 1.0.0 validation run passed 163 checks in both Debug and Release, with 25 exact reference image matches in each. See the [separate validation guide](external-helper-functions/README.md) for the test inputs, scope and OAM diagnostic adjustment.

## License

[GNU General Public License v3.0](../LICENSE)
