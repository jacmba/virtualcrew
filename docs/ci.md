# CI/CD on GitHub Actions

## Verdict

- **Fully hosted CI/CD (GitHub-hosted runners only) is not feasible** for the installer today. Three inputs of
  `scripts/package.ps1` cannot be obtained on a hosted runner (see the table).
- **Feasible with a self-hosted Windows runner on the maintainer's PC**, which already has Qt, the MSFS 2024 SDK, Docker
  and Edge. The release pipeline therefore targets `[self-hosted, windows, msfs-sdk]`.
- **Partly feasible on hosted runners:** the pure layers (preset `core`, no Qt, no SimConnect) and the installer (pure
  Win32, no Qt) build and pass their tests on `windows-2022`. `ci.yml` runs that on every push and PR.

## Dependency table

| Dependency | Where it is used | Hosted runner | Blocker? |
|---|---|---|---|
| MSVC / VS 2022 (`vswhere`, `vcvars64.bat`, VC143 CRT redist) | `build.ps1`, `package.ps1`, `installer/build.ps1` | `windows-2022` has VS 2022 Enterprise at the standard `Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe`, with `VC\Redist\MSVC\<ver>\x64\Microsoft.VC143.CRT`. `windows-latest` may be the 2025 image (VS 2022 + 2026 side by side, `-latest` could pick the wrong one): pin `windows-2022`. | No |
| CMake, Ninja | all scripts | On PATH on hosted images (the scripts prepend `C:\Qt\Tools\...`, harmless if absent) | No |
| Qt 6.8.1 `msvc2022_64` (Core Gui Widgets Multimedia Network HttpServer WebSockets) | `CMakePresets.json`, `build.ps1`, `package.ps1` (`windeployqt`) | `jurplel/install-qt-action` (`version: 6.8.1`, `arch: win64_msvc2022_64`, `modules: qtmultimedia qthttpserver qtwebsockets`) would work. The scripts now honour `QT_ROOT` (default unchanged). | No, but only useful together with the rows below |
| SimConnect SDK (`SimConnect.h`, `.lib`, `.dll`) | `app/CMakeLists.txt` (`$ENV{MSFS2024_SDK}` then `C:/MSFS 2024 SDK`), copied into the installer | Not in the repo (`git ls-files` finds none) and only distributed by the MSFS SDK installer; the SDK licence does not allow republishing it in a public repo or a public cache. | **Yes** on hosted. Private artifact/secret would work technically but is a licence risk on a public repo |
| MSFS 2024 SDK `Samples\DevmodeProjects\EFB\PackageSources\efb_api` and `vendor` | `efb/build.ps1` copies them into `efb/sdk` (git-ignored) | Same licence situation as above | **Yes** on hosted |
| Docker with **Linux** containers (`node:20-bookworm-slim`) | `efb/build.ps1` (`docker compose run build`) | Hosted Windows runners run Windows containers only; a Linux node image cannot run | **Yes** on hosted |
| `fspackagetool` + the simulator | `toolbar/build.ps1 -CompilePanel` only | Not needed in a normal run: the compiled panels `toolbar/prebuilt/*.spb` are committed and `package.ps1` calls `build.ps1` without `-CompilePanel`. Only re-compiling a changed panel XML needs MSFS, and that is a manual developer step | No |
| Python 3 + Edge/Chrome (headless, PDF manuals) | `docs/manual/build_manual.py` called by `package.ps1` | Python and Edge are on `windows-2022` | No |
| Vosk 0.3.45 engine + `en`/`es` models | `scripts/fetch_vosk.ps1` (SHA-256 pinned, ~100 MB) | Downloads fine; cache `third_party/vosk` + `models/vosk` with `actions/cache` on hosted. On self-hosted the folders simply persist (`clean: false`) | No |
| Voice WAVs, effects, `phrases.json` | `package.ps1` | Committed under `voices/` | No |
| GoogleTest | unit tests | `FetchContent` download | No |
| Installer build | `installer/build.ps1` | Only MSVC + CMake, embeds the payload zip | No |
| Code signing | `package.ps1 -Sign` | No certificate yet | Not used; placeholder comment in `release.yml` |
| Disk/time | | Hosted: 14 GB free on C:, 6 h limit; a Qt build plus the package fits easily | No |

Options for the SDK problem, honestly compared:

1. **Self-hosted runner on the maintainer's PC (chosen).** Everything is already installed, no licence question, no
   download time, incremental builds, Docker image cached. Costs: the PC must be on and the runner service running;
   a build uses the PC while you may be flying; the runner executes workflow code with your user rights (see Security).
2. **Hosted runner with the SDK as a private artifact/secret.** Needs a ~GB SDK zip stored privately (a GitHub secret is
   limited to 48 KB, so it would have to be a private release/artifact or cloud storage with a token) and a Linux-container
   workaround for the EFB build (for example split the job: EFB on `ubuntu-latest`, upload the package, consume it in the
   Windows job). The SDK licence status of storing it on GitHub is unclear to me and should be verified before doing this.
   It is more moving parts for a one-person project, so not recommended now.
3. **Commit the built EFB/toolbar packages** and give `package.ps1` a `-SkipSimPackages` switch. This would remove the
   SDK need for those two parts, but the app still needs `SimConnect.h/.lib/.dll` to build, and committing build outputs
   (the EFB bundle embeds SDK-derived code) invites staleness. Not done.

## What was added

- `.github/workflows/release.yml`: push to `release/**` on the self-hosted runner. Steps: checkout (full history),
  read version from `CMakeLists.txt`, fail if `v<version>` already exists, check the toolchain, fetch Vosk,
  `scripts/build.ps1 -Preset debug` (builds and runs ctest), `scripts/package.ps1`, SHA-256 file, release notes from
  the matching `## [x.y.z]` section of `CHANGELOG.md` (falls back to a one-line body), upload a 14-day workflow
  artifact, then `softprops/action-gh-release` creates tag `v<version>` on the commit and the GitHub Release with
  `dist\VirtualCrewSetup-<version>.exe` and `.exe.sha256`. Versions starting with `0.` are marked pre-release.
  Concurrency group per ref, `permissions: contents: write`.
- `.github/workflows/ci.yml`: job `core` (hosted `windows-2022`, push + PR to master: preset `core` tests and installer
  tests) and job `full` (self-hosted, **push to master only**: Qt build and all tests).
- Backwards-compatible script changes, defaults unchanged: `QT_ROOT` env var overrides the Qt location in
  `scripts/build.ps1` (also passes `-DCMAKE_PREFIX_PATH`), and `scripts/package.ps1`; `efb/build.ps1` takes its `-Sdk`
  default from `MSFS2024_SDK` (the CMake and toolbar scripts already did).

Release flow: create `release/1.0.1` from master after bumping the version everywhere and adding the changelog
section, push it, and wait for the Release. A second push to the same branch fails at the tag check on purpose: bump
the version for a new release (or delete the tag and release by hand to retry a failed publish).

## Setup steps for the maintainer

1. **Repository settings**
   - Settings > Actions > General > Workflow permissions: "Read and write permissions" (the release workflow also
     declares `contents: write`).
   - Settings > Actions > General > Fork pull request workflows: "Require approval for all outside collaborators".
   - Optional: protect `release/**` and `master` so only you can push (a push to `release/**` publishes a release).
2. **Install the runner on the PC.** Settings > Actions > Runners > New self-hosted runner > Windows x64 shows the exact
   commands and a one-hour registration token. They look like this (use the downloaded version and token, do not reuse
   these placeholders):
   ```powershell
   mkdir C:\actions-runner; cd C:\actions-runner
   Invoke-WebRequest -Uri https://github.com/actions/runner/releases/download/v<ver>/actions-runner-win-x64-<ver>.zip -OutFile runner.zip
   Expand-Archive runner.zip -DestinationPath .
   .\config.cmd --url https://github.com/jacmba/virtualcrew --token <TOKEN> --labels msfs-sdk --unattended
   ```
   `self-hosted` and `windows` labels are added automatically; `--labels msfs-sdk` adds the third. When asked, install
   it as a Windows service (`--runasservice`, needs an elevated prompt) so it survives reboots, with an account that has
   the same Qt/SDK/Docker access as you. Docker Desktop must be able to run (the EFB script starts it if its engine is
   stopped; Docker Desktop must be configured to start for that user, with Linux containers).
3. **Machine prerequisites (already true on the maintainer PC):** VS 2022 with C++ workload, Qt 6.8.1 msvc2022_64 in
   `C:\Qt` (or set the machine env var `QT_ROOT`), MSFS 2024 SDK in `C:\MSFS 2024 SDK` (or env var `MSFS2024_SDK`),
   Docker Desktop, Python 3 on PATH, Edge or Chrome, Git. Set environment variables machine-wide and restart the runner
   service so it sees them. The release workflow checks these paths first and fails early with a clear message.
4. **No secrets are needed.** `GITHUB_TOKEN` is enough. Code signing is not wired: when a certificate exists, import it
   in the runner user's store and add `-Sign` to the package step (marked `TODO` in `release.yml`).

## Security: self-hosted runner on a public repository

A self-hosted runner runs whatever a workflow says, with your user rights and access to your files. Therefore:

- `release.yml` triggers only on `push` to `release/**` (needs write access to the repo) and checks the repository name.
- `ci.yml` runs the `full` job only for `push` to master. **Pull requests, especially from forks, never reach the
  self-hosted runner**; they get only the hosted `core` job. Do not add `pull_request` or `pull_request_target`
  triggers to a job with `runs-on: self-hosted`.
- Keep "Require approval for all outside collaborators" enabled, review workflow changes in PRs, and do not store
  secrets on the PC that the runner user can read if you do not need that.
- Consider a dedicated Windows user for the runner service.

## Risks and notes

- The release run needs the PC to be on and the runner idle; it blocks other runs of the same ref only (concurrency
  group), and the build competes with a running simulator for CPU and disk.
- `actions/checkout` uses `clean: false` so `third_party/vosk`, `models/vosk`, `efb/sdk` and `build/` persist. If a
  stale cache ever causes odd results, delete `build/` in the runner's `_work` folder.
- `package.ps1` calls the other scripts through `powershell -File`; warnings such as a stale toolbar panel hash do not
  fail the run. Read the log of the first run.
- The EFB manifest version and other version files are bumped by hand; only `CMakeLists.txt` drives the tag.
- Unsigned installers trigger SmartScreen; the release body says so.
- First run: try a throwaway branch such as `release/0.0.1-test` only if the CMake version is also unused as a tag,
  otherwise the pipeline will publish a real release. A dry run without publishing can be done by running the same
  commands locally (`scripts\build.ps1 -Preset debug`, `scripts\package.ps1`).
- `softprops/action-gh-release@v2` and `actions/*@v4` are referenced by tag; pin to commit SHAs if you want stricter
  supply-chain safety.
