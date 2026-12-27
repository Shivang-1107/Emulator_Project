# Development tools

The application builds without this directory. The [test project](automated-test-functions/CMakeLists.txt) builds its own copy of the current `GameBoyCore` target. Only that project enables CTest. No test runner, test ROM or report ships in the Windows ZIP.

## Run the automated checks

From `Game_Boy` in PowerShell, use the same Visual Studio C++ toolchain as the emulator.

```powershell
$h = "external-helper-functions/automated-test-functions"
cmake -S $h -B "$h/build" -A x64
cmake --build "$h/build" --config Release
ctest --test-dir "$h/build" -C Release -j 4 --output-on-failure
```

A clean checkout includes six built-in checks. CMake registers additional tests when their inputs are available at configuration time. Local `roms/*.gb` files enable the game check. Use Debug in both commands to test a Debug build.

## Optional test suites

Review [the download script](automated-test-functions/tools/fetch.cmake) before running it. This step uses the network. Run the following from the same PowerShell session. The image comparison requires Python and Pillow.

```powershell
cmake -DWITH_SDL=ON -P "$h/tools/fetch.cmake"
cmake -S $h -B "$h/build" -A x64
cmake --build "$h/build" --config Release
ctest --test-dir "$h/build" -C Release -j 4 --output-on-failure
python "$h/tools/compare_frames.py" --config Release
```

The full local run used 163 checks and 25 image comparisons per configuration. The optional SDL checks use dummy drivers. They cannot verify speaker quality, physical controller feedback or the native Windows interface.

The runner applies a diagnostic workaround to the known Blargg OAM `7-timing_effect` input after checking its identity. Treat that result separately when comparing against an unmodified suite. See [runner source](automated-test-functions/src/runner.cpp) and [suite definitions](automated-test-functions/tools/suites.cmake).

Downloaded inputs, reports and archived validation files stay in the ignored helper `build/` directory. See also [speed measurements](performance/README.md) and [interface checks](ui-checks/README.md).
