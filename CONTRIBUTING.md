# Contributing to Virtual Crew

Thanks for your interest. Virtual Crew is a hobby project maintained in spare time, so reviews may take a while. Bug
reports from real flights are as valuable as code.

## Reporting a bug

Open an issue on GitHub with:

- What you expected the crew to do and what it did (phase, flow or checklist, the item).
- Aircraft, simulator version (MSFS 2024, Store or Steam) and Virtual Crew version (window title or `virtualcrew.exe`
  properties).
- The relevant lines of the log of the main window. For adapter problems (SimConnect, input events), the debug
  output of the application, which [DebugView](https://learn.microsoft.com/sysinternals/downloads/debugview) can
  capture (attach it as a file).
- If a cockpit control does not move: the input event name and values, as shown by the simulator's developer mode
  (Tools > Behaviors > InputEvents). Remember that most 737 toggles are inverted (0 ON, 1 OFF).

## Suggesting a feature

Open an issue before writing a large change, so we can agree on the approach. Procedures follow the Boeing SOP (FCOM
normal procedures and the FCTM): when you propose a change to a flow, checklist or callout, say which document and
section it comes from.

## Development setup

See [README.md](README.md) (requirements, build and run) and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). In short:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Preset debug
```

builds everything and runs the tests. `virtualcrew-testbench.exe` flies the crew against a simulated aircraft, without
the simulator: use it to check flows and checklists before testing in MSFS.

## Code guidelines

- Follow the conventions of [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#conventions): hexagonal layers, one class per
  file, `domain`, `application` and `aircraft/*` with the standard library only (no Qt, no SimConnect).
- C++20 with MSVC. Match the style of the surrounding code (4 spaces, braces on the same line, `trailing_` members).
- Code, comments, docs, commit messages and voice phrases in English.
- Add or update unit tests (GoogleTest) for domain, application and aircraft changes; the complete-flight replay of
  the aircraft module must still pass.
- New voice phrases go in `voices/en/phrases.json` (and the other languages) and are generated for both voices with `voices/generate_voices.py --lang <lang>`
  (see [voices/README.md](voices/README.md)). Commit the WAV files.
- Do not commit build outputs, the MSFS SDK files (`efb/sdk/`) or anything under `dist/`.

## Pull requests

1. Fork the repository and create a branch from `master`.
2. Keep each pull request to one topic; describe what changes and how you tested it (unit tests, testbench, a flight
   in the simulator with which aircraft).
3. `scripts\build.ps1 -Preset debug` must build without warnings and pass all tests.
4. Write commit messages as a short sentence in the imperative or descriptive form, e.g.
   `Secondary button skips a checklist item in discrepancy`.

## License of contributions

Virtual Crew is licensed under the [GNU GPL version 3 or later](LICENSE) with an
[additional permission](LICENSE-EXCEPTION.txt) for the Microsoft Flight Simulator SDK. By submitting a contribution
you agree that it is licensed under those same terms, and you certify the
[Developer Certificate of Origin](https://developercertificate.org/): you wrote it, or have the right to submit it
under that license. Sign off your commits to say so:

```powershell
git commit -s -m "Your message"
```

Do not submit code, images, sounds or aircraft data copied from other add-ons, the simulator or aircraft manuals
unless their license allows it. The Virtual Crew and Jacinsoft logos are not part of the GPL (see
[branding/TRADEMARKS.md](branding/TRADEMARKS.md)).
