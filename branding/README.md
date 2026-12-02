# VirtualCrew branding

## Brand

- **Product**: VirtualCrew (symbol: winged "V" with a green check mark).
- **Developer**: JacinSoft (symbol: "J" with a navy wing on top and an amber hook with a "<" code chevron).
- **Colours**

| Use | Hex |
| --- | --- |
| Icon background / dark UI | `#0B0F14` |
| Left wing (blue) | `#1565C0` |
| Right wing (light blue) | `#42A5F5` |
| Check mark (green) | `#2E7D32` |
| JacinSoft navy | `#0B1F3A` |
| JacinSoft amber | `#F5A623` |
| Monochrome glyph (MSFS toolbar) | `#FFFFFF` |

- **Fonts (suggested)**: Barlow (UI, body) and Montserrat (titles, wordmark).

## Files

`source/` holds the AI-generated reference images (not used at build time except the cockpit photo).

Hand-made vector files (viewBox 0 0 256 256, transparent unless noted):

- `virtualcrew-symbol.svg`: full symbol (three stripes per wing).
- `virtualcrew-symbol-small.svg`: two thicker stripes per wing, for 16-32 px.
- `virtualcrew-icon.svg`, `virtualcrew-icon-small.svg`: symbol on the `#0B0F14` rounded square (symbol about 70% of the square).
- `virtualcrew-mono.svg`: all white small symbol (check separated by a gap), for the MSFS toolbar.
- `jacinsoft-symbol.svg`, `jacinsoft-symbol-white.svg`: the J, in colour and all white.

Generated files in `out/` (committed):

- `virtualcrew.ico` (16, 20, 24, 32, 40, 48, 64, 128, 256 px, PNG entries; small icon up to 32 px), `virtualcrew-256.png`, `-64.png`, `-32.png`, `-16.png`.
- `virtualcrew-mono-64.png` (white on transparent, only for checking).
- `jacinsoft-256.png`, `jacinsoft-white-256.png`.
- `installer-background.png` (1280x840 = 640x420 at 2x; photo crop with a dark gradient on the left 45% for white text).
- `installer-banner.png` (1280x160 darkened strip).

## Regenerate

```powershell
powershell -ExecutionPolicy Bypass -File branding/build.ps1
```

This builds `branding/tools` (Qt 6 Core/Gui/Svg console tool `brandtool`, build dir `build\branding`) with the MSVC toolchain and rewrites everything in `out/`. No downloads are needed. `brandtool` commands: `png <svg> <out> <size>`, `ico <out> <small.svg> <full.svg>`, `image <in> <out> [crop=x:y:w:h] [resize=WxH] [darken=0..1] [gradient=leftPct:alphaPct]` (reads `.webp` via Qt's qwebp plugin).
