# Emulator architecture

[User guide](../README.md) · [Development history](Development.md) · [Validation](../external-helper-functions/README.md)

## From a ROM to a frame

1. [The Windows entry point](../main.cpp) creates memory and starts the [frontend](../frontend/frontend.cpp).
2. [The session code](../emulator/emulator.cpp) loads the cartridge, prepares the CPU, resolves the game's save slots and loads persistent cartridge data.
3. The CPU executes instructions through the memory bus. The bus routes accesses to cartridge banks, RAM and hardware registers.
4. A frame spans 70,224 CPU cycles. The loop carries extra cycles into the next frame. With two sessions it steps the CPU with the lower accumulated cycle count first.
5. The frontend presents video and audio, handles input and schedules redraws independently of accelerated emulation.

## Source map

| Directory | Responsibility |
| --- | --- |
| [emulator](../emulator/) | Game startup and single or linked frame execution |
| [boot](../boot/) and [cartridge](../cartridge/) | Boot image handling, ROM loading, banking and cartridge persistence |
| [cpu](../cpu/), [interrupts](../interrupts/) and [timer](../timer/) | Instructions, interrupt service and timing |
| [memory](../memory/) and [io](../io/) | Address mapping, joypad, DMA, serial transfers and printer |
| [ppu](../ppu/) and [apu](../apu/) | Video and sound generation |
| [savestate](../savestate/) | Snapshots, file locations and migration |
| [frontend](../frontend/) | Windows UI, optional SDL frontend, settings, gallery and speed controls |

## Build boundaries

The [application project](../CMakeLists.txt) builds `GameBoyCore` and the available frontends. The Windows package installs the native executable, quick-start guide and repository license.

The [validation project](../external-helper-functions/automated-test-functions/CMakeLists.txt) imports the core as a subdirectory in its own build tree. The application never imports the validation project. Its test inputs, downloads and reports stay outside the release package.
