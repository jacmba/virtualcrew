# Troubleshooting the build

Build: `powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Preset debug [-BuildDir build\<name>] [-Target <t>] [-NoTest]`.
Use your own `build\<name>` folder when several agents work at once.

## A test or testbench exe does not start (missing DLL, exit code -1073741515)

1. Qt DLLs are not on the PATH. `scripts\build.ps1` sets it for itself only. In your shell:
   `$env:Path = "C:\Qt\6.8.1\msvc2022_64\bin;$env:Path"`.
2. Run again, e.g. `.\build\<name>\app\vc_tests.exe --gtest_filter=Suite.*`.

## `ctest` is not found

`ctest` is not on the PATH outside `scripts\build.ps1`. Run the test executables directly (after the step above):
`app\vc_tests.exe` (domain, application, aircraft; no Qt), `app\vc_qt_tests.exe` (adapters), `app\vc_testbench_tests.exe`.
Use `--gtest_filter=` and `--gtest_list_tests`.

## Link error: cannot open `virtualcrew-testbench.exe` (LNK1104) or access denied

A running testbench locks its exe. Quit it (stop only the process you started) and rebuild. If it cannot be stopped, rename
it to `virtualcrew-testbench.old.exe` (Windows lets you rename a running exe) and build again; delete the `.old.exe` later.
The same for `virtualcrew.exe`.

## MSVC C2026: string too long

A single string literal over about 16,380 bytes (common in long HTML or JSON in a `.cpp`). Split it into adjacent literals
(`"part one" "part two"`, each under the limit) or into a raw string per chunk joined by the compiler; never one huge literal.

## Vosk not found / "speech recognition not available"

The engine and models are downloaded, git-ignored: `powershell -ExecutionPolicy Bypass -File scripts\fetch_vosk.ps1`
(`-Force` to repeat). It fills `third_party\vosk\` and `models\vosk\en`, `models\vosk\es`. Tests that need the model are skipped
without it; everything else builds.

## CMake did not see new files / odd configure errors

Sources are collected with `GLOB_RECURSE CONFIGURE_DEPENDS`: adding a file normally re-runs CMake by itself. If not, delete
`build\<name>\CMakeCache.txt` or reconfigure: `cmake --preset debug -B build\<name>` (inside the MSVC environment:
use `scripts\build.ps1`, which loads `vcvars64.bat`).

## GoogleTest download fails

`FetchContent` downloads googletest 1.15.2 on the first configure (needs network). Reuse an existing build folder when offline.

## Line endings and strange characters after an edit

Files are CRLF. If a diff shows every line changed, the endings were converted: restore and redo the edit. A raw 0x01 byte
in generated text means `\1` in a regex replacement was misinterpreted (seen once in `check_catalogue.py`).
