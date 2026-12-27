# Game Boy Emulator development history

[User guide](../README.md) · [Architecture](Architecture.md) · [Validation tools](../external-helper-functions/README.md)

This log records each phase as it was completed. Earlier commands, shortcuts and limitations describe those builds. For the current controls and setup, use the user guide.

## Phase 0

Set up the project skeleton and build pipeline, and built a ROM loader that reads a
Game Boy ROM file, parses its header, and verifies the header checksum.

### What it currently does
- Loads a `.gb` ROM file into memory as a raw byte buffer
- Parses the cartridge header: title, cartridge type, ROM size code, RAM size code, header checksum
- Converts ROM/RAM size codes into actual KB values
- Recalculates the header checksum and verifies it against the stored value
- Tested against `Tetris.gb` and `Pokemon_Red.gb` — checksum PASS on both

### Known limitations
- No CPU emulation yet — only header metadata is read, nothing is executed
- ROM path is hardcoded in `main.cpp`; no file picker yet
- Only tested against 2 ROMs so far

### Tools and environment
- CMake 4.3.5
- Visual Studio Community 2026, C++17
- Windows

## Phase 1 — CPU Core and Instruction Set

Implemented the Game Boy CPU core with registers, flags, instruction decoding,
and instruction cycle counts.

### What was added
- All legal base instructions and all 256 CB-prefixed operations
- Register and memory loads, arithmetic, logic, and comparisons
- Increments, decrements, rotations, shifts, and bit operations
- Stack operations, jumps, calls, returns, and restart instructions
- CPU control instructions: HALT, STOP, DI, EI, and RETI
- Temporary 64 KB writable memory for instruction execution and stack storage

### Verification completed
- Successfully built using CMake and Visual Studio 2026
- Loaded `Pokemon_Red.gb` and matched the expected cartridge information and checksum
- Executed five instructions with the expected register values, program counter values, and cycle counts: NOP, JP, CP, JR Z, and XOR A

This verifies the initial execution path. The complete instruction set has not
yet been tested.

### Current limitations
- Memory is a temporary flat buffer; the Game Boy memory map is not implemented
- Interrupt servicing is pending
- STOP wake-up still needs hardware integration
- Execution currently prints five CPU steps; games are not yet playable

## Phase 2 — Memory and Bus/MMU

Moved memory access out of the CPU into a separate Memory component.
main.cpp now creates the memory bus and connects the CPU to it.

### What was added
- Address routing for ROM, video RAM, cartridge RAM, work RAM, sprite memory, I/O storage, high RAM, and the interrupt-enable register
- Echo RAM sharing storage with the corresponding work RAM
- ROM write protection
- Ignored writes and placeholder reads of 0xFF for unusable memory
- A temporary unbanked cartridge RAM window, sized from the ROM header
- Terminal checks displaying expected values, actual values, and PASS/FAIL
- Updated CMake configuration to include the memory module

### Verification completed
- Successfully built and ran the updated program
- All 12 memory demonstration checks passed
- Verified sample reads and writes, ROM write protection, and echo RAM mirroring
- The five-instruction CPU trace still matched its expected values and cycle counts

These checks verify the demonstrated cases, not every address or hardware behavior.

### Current limitations
- ROM banks remain fixed; cartridge banking and RAM enable controls are pending
- Pokemon Red requires 32 KB cartridge RAM; currently only an 8 KB unbanked window is available
- I/O registers store bytes without hardware behavior
- PPU and DMA memory access restrictions are pending
- Unusable-memory reads use a simplified placeholder behavior
- Games are not yet playable

## Phase 3 — Interrupts

Added an interrupt controller and connected it to the memory bus and CPU.

### What was added
- Interrupt-enable (IE) and interrupt-request (IF) registers
- Request and acknowledgement support for VBlank, LCD STAT, Timer, Serial, and Joypad interrupts
- Priority selection when multiple enabled interrupts are pending
- CPU interrupt servicing: disable IME, save the return address on the stack, clear the serviced request, and jump to its handler
- Interrupt entry taking 20 CPU cycles
- Integration with delayed EI, DI, RETI, and HALT behavior
- Terminal demonstrations displaying expected values, actual values, and PASS/FAIL

### Verification completed
- Successfully built and ran the updated program
- All displayed interrupt checks passed
- Verified all five handler addresses and their priority order
- Verified saved return addresses, stack pointers, and request acknowledgement
- Verified interrupt-entry and RETI cycle counts
- Verified delayed EI, DI cancellation, and RETI restoring execution and IME
- Verified HALT waiting, wake-up with IME enabled or disabled, and a HALT-bug case
- Existing memory checks and the five-instruction Pokemon Red trace still passed

These checks verify the demonstrated cases, not every interrupt timing edge case.

### Current limitations
- Demonstrations generate interrupt requests directly
- Timers, graphics, serial, and joypad hardware will generate requests when their components are implemented
- Timing is handled at instruction level, without individual bus-cycle scheduling
- Games are not yet playable

## Phase 4 — Timers

Added the divider and programmable timer, connected to CPU cycles and the
interrupt controller.

### What was added
- DIV, TIMA, TMA, and TAC registers mapped at 0xFF04–0xFF07
- Divider counting and all four selectable TIMA clock speeds
- Falling-edge timer increments, including effects from DIV and TAC writes
- TIMA overflow followed by a four-cycle delay before reloading TMA
- Automatic timer interrupt requests when the reload occurs
- TIMA writes cancelling a pending reload and interrupt request
- Timer updates during CPU instructions, HALT waiting, and interrupt entry
- DIV reset and paused timer updates during STOP
- Terminal demonstrations with expected values, actual values, and PASS/FAIL

### Verification completed
- Successfully ran the updated program
- All 36 timer demonstration checks passed
- Verified divider counting, timer frequencies, overflow delay, and TMA reload
- Verified reload cancellation and DIV/TAC falling-edge effects
- Verified a timer-generated interrupt waking the CPU from HALT, reaching the timer handler, and returning through RETI
- Verified timer advancement during instructions and interrupt entry
- Verified STOP divider reset, paused counting, and external wake-up
- Existing memory checks, interrupt checks, and the Pokemon Red CPU trace passed

These checks verify the demonstrated cases, not every hardware timing edge case.

### Current limitations
- CPU cycles advance the timer in instruction-sized batches
- Exact register-write behavior during the reload cycle remains pending
- STOP wake-up is explicit; joypad wake-up integration is pending
- Games are not yet playable

## Phase 5 — PPU/Graphics and Display

Added the initial DMG graphics renderer and a native Windows display window.
The application now launches a visual graphics demonstration instead of the
earlier terminal demonstrations.

### What was added
- A 160 × 144 framebuffer using four green shades
- Background tile rendering and scrolling
- Window-layer rendering with a separate tile map
- Sprite rendering with transparency, palettes, flipping, and priority handling
- Support for 8 × 8 and 8 × 16 sprites, with up to 10 selected per scanline
- LCD control, status, scrolling, palette, and window-position registers
- Scanline progression through OAM search, rendering, HBlank, and VBlank
- VBlank and STAT interrupt requests
- CPU access restrictions for VRAM and OAM during relevant LCD modes
- A centered, resizable display with integer scaling
- Double buffering to prevent visible clearing between screen updates
- On-screen graphics-check results, frame counter, and pause status

### Demonstration and controls
- Four-shade background scrolls horizontally
- Checkerboard window layer remains stationary at the bottom
- A sprite with a light center and dark outline moves across the screen
- Space pauses or resumes animation
- Esc or the close button exits the application

The sprite intentionally resets to the left after reaching the right side.
Its abrupt loopback is demonstration behavior.

### Verification completed
- Successfully built and linked in the original build directory
- On-screen graphics checks reported PASS
- Automated graphics checks covered sample background, window, and sprite pixels, LCD modes, VRAM access restrictions, and VBlank/STAT requests
- All 15 manual checklist items passed, including launch, animation, centering, resizing, pause/resume, closing, relaunching, minimizing, and rebuilding
- Repaint flicker was resolved through double buffering and visually rechecked

These checks verify the demonstrated cases, not complete PPU accuracy.

### Build adjustment
Windows reported file-mapping errors while updating generated build files.
Incremental linking and MSBuild file-access tracking were disabled as a workaround.
The original build directory now builds successfully; the temporary build-phase5
directory was removed.

### Current limitations
- The launcher runs a graphics demonstration rather than a game ROM
- Rendering uses fixed scanline timing without a pixel FIFO or variable Mode 3 timing
- Advanced LCD timing quirks remain pending
- Earlier CPU, memory, interrupt, and timer demonstrations are not currently executed by the graphics launcher
- Games are not yet playable

## Phase 6 — Joypad and Serial

Added joypad input and serial transfer handling, connected to the memory bus
and interrupt controller.

### What was added
- JOYP register at 0xFF00 with direction/button selection and active-low inputs
- Support for all eight Game Boy buttons and simultaneous presses
- Joypad interrupt requests when selected input bits change from high to low
- CPU STOP wake-up through joypad input
- Keyboard input with held-button display and sprite movement
- Input release when the application loses focus, preventing stuck buttons
- Shared keyboard bindings that remain active until all corresponding keys are released
- SB and SC serial registers at 0xFF01–0xFF02
- Internal-clock serial transfers at the DMG rate, completing eight bits in 4096 CPU cycles
- External-clock pulse support and serial interrupt requests on completion
- Serial transfer cancellation and an on-screen transfer demonstration
- On-screen sample regression checks for CPU, memory, interrupts, and timers
- A --self-check launch option that runs automated checks without opening a window

### Controls
- Arrow keys or WASD: move the demonstration sprite
- Z / X: A / B
- Enter: Start
- Either Shift key: Select
- F2: start a serial demonstration transfer
- Space: pause or resume
- Esc: close

The sprite now moves through keyboard input rather than automatic animation.
Pressing F2 sends 0xA5; with no cable connected, the received byte becomes 0xFF.

### Verification completed
- Successfully built and passed automated self-checks
- All on-screen check groups reported PASS
- All 16 manual checklist items passed after keyboard remapping
- Verified arrow/WASD movement, button mappings, simultaneous input, shared bindings, and release on focus loss
- Verified internal serial transfer timing, external-clock input, cancellation, and completion interrupts through automated checks
- Verified repeated manual serial transfers and paused/resumed transfers
- Graphics, scrolling, centering, flicker prevention, pause/resume, minimizing, closing, relaunching, and rebuilding remained functional

These checks cover selected cases rather than exhaustive hardware validation.

### Current limitations
- The application still runs an interactive demonstration rather than a game ROM
- Internal serial transfers simulate a disconnected cable
- External-clock pulses are supported, but connecting two emulators is not implemented
- Serial clock alignment and other detailed hardware timing remain simplified
- Regression checks cover samples of earlier features, not their complete behavior
- Games are not yet playable

## Phase 7 — DMA

Added OAM DMA transfers, connected to the memory bus, CPU access restrictions,
and sprite demonstration.

### What was added
- DMA register at 0xFF46, selecting the source memory page
- Transfer of 160 bytes into OAM at 0xFE00–0xFE9F
- A four-cycle startup delay followed by one byte transferred every four CPU cycles
- CPU access restricted to high RAM during active transfers
- Restarting an active transfer through another write to 0xFF46
- DMA source reads independent of CPU VRAM access restrictions
- Continued timer, serial, and PPU updates during transfers
- Demonstration sprite updates through DMA
- On-screen DMA checks, completed-transfer counter, and ON/OFF status
- F3 toggling DMA updates: disabling them freezes the sprite while background scrolling continues

### Verification completed
- Successfully built and passed automated self-checks
- All on-screen check groups reported PASS
- All 19 manual checklist items passed
- Verified transfer timing, all 160 copied bytes, CPU access restrictions, and execution from high RAM
- Verified transfer restart and transfers from ROM, work RAM, and VRAM
- Verified DMA disabling, resuming, and sprite position updates
- Earlier input, serial, graphics, pause/resume, resizing, minimizing, closing, relaunching, and rebuilding remained functional

These checks cover selected cases rather than exhaustive hardware validation.

### Current limitations
- DMA uses a simplified DMG timing and bus model
- Exact startup/restart edge cases and bus-conflict behavior remain approximate
- DMA interaction with PPU sprite rendering remains simplified
- CPU memory accesses are still handled at instruction level
- Games are not yet playable

## Phase 8 — Cartridge Banking

Added cartridge memory controllers, connected to the memory bus and DMA
source reads.

### What was added
- MBC1, MBC2, MBC3 banking without RTC, and MBC5 support
- ROM bank selection through cartridge control registers
- Cartridge RAM allocation, bank selection, and enable controls
- MBC1 banking modes and upper ROM bank selection
- MBC2 internal 512 × 4-bit RAM and address-based register selection
- MBC5 nine-bit ROM bank selection
- DMA reads from the currently selected cartridge bank
- On-screen banking checks and a bank-switching demonstration
- F4 cycling between demonstration banks, showing different values read from the same address

### Verification completed
- Successfully built and passed automated self-checks
- All on-screen check groups reported PASS
- Verified ROM bank switching across the implemented controllers
- Verified RAM bank isolation, disabled RAM access, and retained values after re-enabling RAM
- Verified MBC2 RAM values and MBC1 banking modes
- Verified DMA transfers from banked ROM
- Manually confirmed the demonstration worked as expected
- Earlier movement, serial, DMA, pause/resume, and display behavior remained functional

These checks cover selected cases rather than exhaustive hardware validation.

### Current limitations
- MBC3 real-time clock cartridges are not supported
- Battery-backed RAM is not saved to disk
- Physical rumble output and uncommon mapper variants remain pending
- Banking checks use synthetic cartridge data
- The application still runs an interactive demonstration rather than a game ROM
- Games are not yet playable

## Phase 9 — APU/Audio

Added the initial Game Boy audio processing unit, connected to the memory
bus, CPU cycles, and native Windows audio output.

### What was added
- Audio registers and wave RAM mapped at 0xFF10–0xFF3F
- Two pulse channels with selectable duty cycles
- Frequency sweep support for the first pulse channel
- Wave channel with programmable waveform data
- Noise channel using a linear feedback shift register
- Channel triggering, length timers, and volume envelopes
- Master audio power, volume, and stereo routing
- Stereo audio generation at 48 kHz
- Native Windows audio playback through WinMM
- Audio pause/resume integrated with the demonstration
- On-screen audio checks, selected channel, and audio device status
- F5 cycling between OFF, Pulse 1, Pulse 2, Wave, and Noise

### Verification completed
- Successfully built and passed automated self-checks
- Verified audio register behavior and master power control
- Verified channel triggering, length expiration, and DAC disabling
- Verified sample generation, stereo routing, and wave RAM retention
- Manually confirmed audible playback of the demonstration channels
- Existing automated regression checks passed

These checks cover selected cases rather than exhaustive hardware validation.

### Current limitations
- Exact DIV synchronization and APU timing quirks remain pending
- Audio mixing and filtering use a simplified model
- Advanced channel behavior requires further hardware validation
- Audio playback uses Windows-specific APIs
- Games are not yet playable

## Phase 10 — Save States

Added persistent save states, ROM selection, and initial gameplay integration,
allowing games to be switched and their progress restored independently.

### What was added
- Three independent save-state slots per ROM
- Automatic identification of games through ROM contents
- Separate save-state storage for each game
- Saving and restoring CPU registers, memory, interrupts, and timers
- Saving and restoring graphics, audio, DMA, joypad, and serial state
- Cartridge banking and external RAM state preservation
- Save-state file versioning and checksum validation
- Protection against corrupted and incompatible save-state files
- Overwrite confirmation for occupied save slots
- On-screen save/load status and saved frame numbers
- Native Windows file picker for dynamically selecting .gb ROMs
- ROM header, size, checksum, and cartridge compatibility checks
- CPU instruction execution, graphics rendering, input, and audio connected through the gameplay loop
- F1 opening or switching ROMs, F6 selecting a save slot, and F7 selecting a load slot

### Verification completed
- Successfully built and passed automated self-checks
- Verified saving, loading, overwriting, and rejection of damaged save files
- Verified CPU, memory, graphics, and audio restoration
- Verified state restoration during active DMA and serial transfers
- Verified nine independent save slots across three synthetic ROMs
- Verified that a fourth ROM received three empty slots
- Successfully tested initial ROM execution and graphics rendering with Pokemon Red and Tetris
- Verified independent save-state paths and restoration using both game ROMs
- Existing automated regression checks passed

These checks cover selected cases rather than exhaustive gameplay and
hardware validation.

### Current limitations
- Full gameplay compatibility requires further testing
- ROMs start from an initialized CPU and hardware state without boot ROM execution
- Switching ROMs requires manually saving progress beforehand
- Save states are separate from native battery-backed cartridge saves
- Unsupported cartridge controllers and Game Boy Color-exclusive ROMs remain pending
- Save-state compatibility across future file format changes is not guaranteed

## Phase 11 — Boot ROM and Game Library

Added boot ROM execution, a dedicated application main menu, and separate
gameplay and library interfaces.

### What was added
- An original built-in 256-byte DMG boot ROM
- CPU execution starting at 0x0000 during boot
- Boot ROM mapping over cartridge addresses 0x0000–0x00FF
- Boot ROM disabling through register 0xFF50
- Hardware initialization and transfer of execution to cartridge address 0x0100
- Direct game startup without an artificial startup delay
- Optional external 256-byte DMG boot ROM selection through F8
- A dedicated game library with automatic discovery of .gb files
- Mouse and keyboard navigation for game selection
- Library refreshing through F5 and external ROM browsing through F1
- Separate main menu and gameplay interfaces
- Save-state management restricted to gameplay
- Unsaved progress warnings before closing or switching games
- Returning to the main menu after closing a game
- Direct application exit from the main menu

### Verification completed
- Successfully built and passed automated self-checks
- Verified boot ROM mapping, register initialization, and cartridge handover
- Verified that disabling the boot ROM restores cartridge memory access
- Verified built-in boot completion before the first rendered frame
- Successfully tested ROM startup and graphics rendering with Pokemon Red and Tetris
- Verified save-state restoration following boot execution
- Manually confirmed game identification, loading, and closing behavior
- Existing automated regression checks passed

These checks cover selected cases rather than exhaustive hardware and
gameplay validation.

### Current limitations
- The built-in boot ROM provides simplified hardware initialization
- External boot ROM compatibility requires further testing
- Game Boy Color boot ROMs are not supported
- Full gameplay compatibility and hardware accuracy require further validation
- Advanced cartridge features and battery-backed save files remain pending

## Phase 12 — Hardware Accuracy, Compatibility and Multiplayer

Improved hardware accuracy, game compatibility, audio playback, and
performance, with additional cartridge support, local multiplayer,
customizable settings, and automated hardware validation.

### What was added
- Cycle-based CPU memory access and improved instruction timing
- Improved interrupt handling, timer synchronization, and DMA behavior
- OAM corruption behavior for supported CPU operations
- Pixel FIFO-based graphics rendering
- Separate background, window, and sprite tile fetching
- Improved sprite priority, rendering delays, and scanline timing
- Graphics register changes during active pixel rendering
- Improved audio synchronization, sampling, mixing, and filtering
- Battery-backed cartridge RAM storage using .sav files
- MBC3 real-time clock support with persistent .rtc files
- Real-time clock latching, halting, day overflow, and elapsed time handling
- MBC5 rumble support with compatible controllers
- Two independent emulator sessions running simultaneously
- Virtual Game Link Cable support for local multiplayer
- Support for linking identical or different compatible game ROMs
- Separate battery-backed save storage when running two copies of the same ROM
- Side-by-side gameplay display with a black divider
- Independent single-player and multiplayer keyboard configurations
- Custom key bindings with duplicate key prevention
- Controller input through XInput
- Persistent application settings and default configuration restoration
- FPS counter, full-screen mode, integer scaling, and background execution settings
- Selectable display palettes and adjustable contrast
- Master volume, individual player volume, mono output, and mute controls
- Updated save-state format with support for partially rendered scanlines
- An additional SDL2-based portable frontend
- Automated compatibility testing using Blargg, Mooneye, DMG Acid2, and Mealybug Tearoom test ROMs
- Pixel-by-pixel graphics comparison against external reference images

### Verification completed
- Successfully built and tested both Debug and Release configurations
- Passed all 158 automated tests in both configurations
- Verified CPU instruction timing, memory access, interrupts, timers, and DMA behavior
- Verified audio register behavior and channel timing
- Successfully passed all 24 Mealybug Tearoom graphics tests
- Successfully passed the DMG Acid2 graphics test
- Verified all 25 reference image comparisons with zero pixel differences
- Verified battery-backed RAM persistence and rejection of damaged save files
- Verified MBC3 real-time clock advancement, latching, halting, and day overflow
- Verified MBC5 rumble register behavior and RAM bank isolation
- Verified save-state restoration during active pixel rendering
- Successfully restored existing save states for Pokemon Red and Tetris
- Verified bidirectional serial transfers between two emulator sessions
- Successfully completed an automated two-player Tetris match through the virtual link cable
- Verified that both game sessions received consistent match results
- Existing automated regression checks passed

These checks cover selected cases rather than exhaustive hardware and
gameplay validation.

### Current limitations
- Full compatibility across all Game Boy ROMs requires further testing
- Exact hardware behavior outside the tested timing cases may remain approximate
- Game Boy Color-exclusive ROMs are not supported
- Uncommon cartridge controllers and specialized cartridge hardware remain unsupported
- Multiplayer is restricted to two local emulator sessions
- Save-state management and ROM switching are disabled during multiplayer
- Multiplayer compatibility with different game versions requires further testing
- Physical controller vibration requires further hardware validation
- The native application interface remains Windows-specific
- The portable frontend does not provide all native application features
- One OAM timing diagnostic requires a test-runner workaround to prevent diagnostic output overflow

## Phase 13 — Extended Game Boy Hardware Support

Extended original Game Boy hardware emulation with improved graphics
timing, memory behavior, and virtual Game Boy Printer support through
the serial communication interface.

### What was added
- Progressive OAM scanning during PPU mode 2
- Improved sprite selection and priority handling
- Improved DMA interaction with sprite scanning and rendering
- DMG-specific LCD STAT interrupt behavior
- Hardware-specific read behavior for unused memory addresses at 0xFEA0–0xFEFF
- Virtual Game Boy Printer support through the serial port
- Printer initialization, data transfer, printing, and status commands
- Compressed and uncompressed printer data handling
- Printer packet checksum validation and error handling
- Printer buffer management and communication timeouts
- Conversion of Game Boy tile data into grayscale images
- Printer palette, margin, and exposure handling
- Print preview and bitmap image export
- Built-in printer test strip with four grayscale shades and a checkerboard pattern
- Automatic gameplay suspension during print preview
- Shared serial port management between multiplayer and printer connections
- Updated save-state format preserving sprite scanning and printer transfer state
- Backward compatibility with existing save-state files
- F9 opening the Game Boy Printer menu during gameplay

### Verification completed
- Successfully built and tested both Debug and Release configurations
- Passed all 160 automated tests in both configurations
- Verified all 158 previous regression tests
- Verified progressive sprite scanning and DMA interaction
- Verified LCD STAT interrupt behavior and unused memory reads
- Verified printer detection through CPU-executed serial communication
- Verified compressed and uncompressed printer data transfers
- Verified printer checksum validation, malformed packet rejection, and communication timeouts
- Verified grayscale image generation, palette handling, and print margins
- Verified save-state restoration during an active printer transfer
- Successfully restored existing save states for Pokemon Red and Tetris
- Verified all 25 graphics reference image comparisons with zero pixel differences
- Manually confirmed printer preview, grayscale shades, checkerboard rendering, and bitmap export
- Manually confirmed returning to gameplay after closing the printer preview

These checks cover selected cases rather than exhaustive hardware and
gameplay validation.

### Current limitations
- Printer communication has been verified using synthetic test data
- Printing directly from compatible commercial game ROMs requires further testing
- Printer exposure and physical printing timing use a simplified model
- Physical printer output is not supported
- Printer output is restricted to digital bitmap images
- Multiplayer and printer connections cannot be active simultaneously
- The printer interface is currently restricted to the native Windows frontend
- Exact DMA and PPU interaction outside the tested cases may remain approximate
- Uncommon cartridge controllers and specialized cartridge hardware remain unsupported

## Phase 14 — Advanced Features and Compatibility

Extended save-state management, multiplayer save compatibility,
cartridge support, and gameplay speed control, with improved audio
processing and frame scheduling during fast-forward. Added screenshot capture and a gallery organized by game.

### What was added
- Expanded save-state support from three to ten independent slots per game
- Save-state timestamps in the native Windows interface
- Shared battery saves and save-state slots between sessions running the same ROM
- Independent save storage for different ROMs
- Individual player selection during multiplayer save-state operations
- Confirmation before disconnecting an active link cable during state restoration
- Backward compatibility with existing save-state files
- Extended MBC3 cartridge banking support
- Support for original Game Boy-compatible .gbc ROMs
- Support for ROM images containing 512-byte copier headers
- Configurable fast-forward speeds of 2x, 3x, and 4x
- Hold and toggle activation modes for fast-forward
- Persistent fast-forward preferences
- F5 activation of fast-forward during gameplay
- Single-frame advancement using the period key while paused
- Pitch-preserving audio time compression during fast-forward
- Adaptive audio processing based on achieved emulation speed
- Smoother audio transitions between normal and accelerated gameplay
- Higher-precision frame scheduling on Windows
- Separation of display redraw frequency from emulation speed
- Reduced unnecessary display updates during accelerated gameplay
- Added F12 and a Screenshot button for capturing the 160 × 144 game screen
- Saved each player's screen separately during local multiplayer
- Added a Gallery button and Ctrl+G for browsing screenshots by game
- Paused gameplay while browsing thumbnails and enlarged screenshots

### Verification completed
- Successfully built and tested both Debug and Release configurations
- Passed all 162 automated tests in both configurations
- Verified all 160 previous regression tests
- Verified save-state creation and restoration across ten slots per game
- Successfully restored existing save states for Pokemon Red and Tetris
- Verified shared battery saves and save-state access between sessions
- Verified independent cartridge memory during multiplayer gameplay
- Verified extended MBC3 ROM and RAM bank selection
- Verified compatible .gbc ROM loading and copier header handling
- Verified rejection of Game Boy Color-exclusive ROMs
- Verified hold and toggle fast-forward activation
- Verified audio duration, pitch preservation, and stereo channel handling
- Verified audio transitions between normal and accelerated playback
- Verified all 25 graphics reference image comparisons with zero pixel differences
- Verified emulation speed through CPU cycle measurements against real elapsed time
- Verified agreement between CPU cycle measurements and the FPS counter
- Verified screenshot capture while paused and gallery persistence after relaunch

### Current limitations
- Fast-forward performance may vary between games and host systems
- The selected 4x speed may not always be fully achievable
- Accelerated audio playback may introduce audible compression artifacts
- Display refresh rates limit the number of physically visible frames
- Shared battery saves retain the most recent cartridge write
- Independent multiplayer progress cannot be merged into a single battery save
- Loading an individual save state disconnects an active link cable
- Game Boy Color-exclusive ROMs remain unsupported
- Compatibility with uncommon cartridge controllers requires further testing
- Full gameplay compatibility requires further validation

### Fast-forward measurements

We counted emulated CPU cycles over elapsed time in the Windows Release build.
At normal speed, 4,194,304 cycles per second and 70,224 cycles per frame
give about 59.73 emulated frames per second.

| Target | Pokémon Red | Tetris |
| --- | --- | --- |
| 2× | 2.00× (119.48 FPS) | 2.00× (119.39 FPS) |
| 3× | 2.97× (177.55 FPS) | 3.00× (179.23 FPS) |
| 4× | 3.70× (220.96 FPS) | 3.80× (227.14 FPS) |

These figures describe the test computer. The FPS counter measures processed
frames. A 60 Hz display can show about 60 distinct frames each second.

### Next
Phase 15 — Final Validation, Optimization, Cleanup and Release

## Phase 15 — Final Validation, Optimization, Cleanup and Release

Prepared the Windows x64 build for distribution and separated development
tools from the application.

### What was added
- Updated the game library with clickable actions and keyboard navigation
- Listed recently played games first and sorted the remaining games alphabetically
- Added the purple handheld icon and simplified the game startup options
- Moved settings, saves and screenshots into a shared per-user folder
- Added migration of missing local saves and settings while retaining the originals
- Grouped the emulator session files under `emulator/`
- Separated automated checks, performance data and interface captures under `external-helper-functions/`
- Added a Windows ZIP package with the executable, quick-start guide and license

### Verification completed
- Built the native Windows application in Debug and Release
- Ran the standalone validation project against the same emulator core
- Passed all 163 checks and matched all 25 graphics references exactly in each configuration
- Verified library navigation, recent game ordering and save migration
- Checked the ZIP contents for development files, user data and ROMs

### Current limitations
- Game Boy Color-exclusive games and some special cartridges remain unsupported
- Link play runs locally on one computer
- Physical controller rumble still needs hardware verification
- The automated checks cover selected hardware behavior and games. One OAM timing case uses a documented diagnostic adjustment in the test runner.

### Release
Version 1.0.0 for Windows x64. See the [user guide](../README.md) for setup,
controls and save management.
