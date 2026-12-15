# Device display layouts

## Geist Sans — standby 14 December 2026

Supersedes the 13 December custom glyph generator. Local SemiBold 600 masks preserve two full-intensity columns on the 1 and identical 11-column 9s in 9 and 119. Weight and physical appearance await review. No flash or deploy.

From live-transit-display on macOS, regenerate with `swift tools/band-glyphs.swift > lib/transit/src/band_glyphs.h`. [Geist variable font](https://raw.githubusercontent.com/google/fonts/main/ofl/geist/Geist%5Bwght%5D.ttf) and [licence](https://raw.githubusercontent.com/google/fonts/main/ofl/geist/OFL.txt) retrieved for this build are in tools/geist. Retain the copyright and SIL OFL notice with distribution. Only coverage tables go into the renderer.

Regeneration matched. After activating the repository virtual environment, native tests passed 89/89 and hub75-live built using the temporary core at /tmp/bandpio.2O2u. RAM 59,892 bytes, flash usage 987,869 bytes, binary 988,240 bytes. SHA-256 `8ac946bb479abf78818427b15ba0aa7287fcfbd0081e1687e6cac80effb8dd9b`. Next, use the temporary firmware preview in the sibling feed experiment before any rollout.

## Minimal Band local build — 13 December 2026

The fifth layout uses `minimal-band` in account settings, device control and persisted firmware settings. Existing defaults and the four earlier layout values are unchanged. Older firmware rejects unknown layouts, so upgrade target displays before exposing the new option. No deployment or flash was performed.

At 64 × 32 the route and band share one colour. The header occupies rows 2–10. Two 30-column slots share rows 16–29, with the scheduled X at rows 27–29. Three-digit labels narrow leading digits only. Long identifiers use progressively reduced widths and finally an ellipsis. Countdown filtering and the 119-minute ceiling come from the shared state logic.

Original paths in `tools/band-glyphs.mjs` produce the checked-in alpha masks. No installed font files or Avenir glyph tables are shipped. To regenerate from the sibling live-transit-feed root with sharp installed, run `node ../live-transit-display/tools/band-glyphs.mjs`. From that same root on macOS, `node experiments/minimal-band/proof.mjs --firmware` compares the approved preview with the C++ renderer. Use `--firmware-preview HOST` instead to temporarily send the C++ frames.

In live-transit-display, activate with `. .venv/bin/activate`, then use `pio test -e native` and `pio run -e hub75-live`. A temporary PlatformIO core copy and cached dependencies avoided sandbox lock restrictions. All 89 native tests passed. RAM 59,892 bytes, flash usage 987,437 bytes, binary 987,808 bytes. Local SHA-256 `13768f80ee0fcf2ccd20c1255feffe9c56b6c3ae10afacb8dd95572a245ad028`. The revised countdown 1 has two full-intensity columns in 119. Physical verification of this revision is pending.

## Rollout — 13 December 2026

Backend commit `eb9b4b4` was deployed successfully. Firmware commit `dc7821f`
was compiled and flashed successfully. The user reports that native firmware
tests and compilation passed, local account layout selection and persistence
were validated, and all four layouts are available in production:

- **Detailed** (`standard`)
- **Big** (`two-arrivals`)
- **Minimal Filled** (`minimal`)
- **Minimal Outlined** (`minimal-outline`)

The user reports that all four appear visually correct on the physical LED; no
further layout defects have been reported. This is user-reported deployment and
hardware validation. The exact deployed Worker version ID was not captured.
The retained local `.pio/build/hub75-live/firmware.bin` artifact has SHA-256
`a6dd45634e45f578c6adbbf11cd23c0d47e1597f35f65decf2e34cd11b3fd74b`; the
record does not independently establish that these exact bytes were flashed.

Next: observe the layouts during normal use before considering visual
refinements. Investigate Movistar/Cloudflare implications for standalone ESP32
connectivity separately; see the central [project status](../../live-transit-feed/PROJECT_STATUS.md#operational-notes).

## Layout implementation history

The account configuration labels the existing `standard` layout **Detailed**
and `two-arrivals` **Big**. Minimal is available with either a filled route-colour
badge (`minimal`) or a transparent badge with a 2 px route-colour outline
(`minimal-outline`). Both use the same large C2 font for the route and countdowns,
with a one-pixel inset from the visible route glyph on every side. The badge sits
above two equal-width arrival fields; each `119′` countdown fits at 2× size. Stop
and destination names are omitted. Both variants use the existing stop/group page
rotation and retain scheduled-arrival X markers above the corresponding time.
Missing or unavailable times use `--`.

The Worker configuration validator, revisioned device control response and
firmware configuration cache accept and preserve both Minimal keys. Older or
missing layout settings continue to default to `standard` (Detailed). Before
the rollout, the focused feed configuration tests passed (5/5); TypeScript and
formatting checks passed. A host C++ pixel check confirmed both 119′ values fit
at 2×, equal visible-glyph padding in both badge treatments, and the scheduled
X position. The earlier local-only status below is historical and superseded by
the rollout record above.

## Big layout

Local implementation recorded 2026-11-29. The account configuration stores the
optional layout key as `standard` or `two-arrivals`; the existing revisioned
device control response carries that choice alongside brightness settings. Feed
v1 remains unchanged. Firmware defaults older or missing values to `standard`
and caches the selected value with the existing configuration record.

`two-arrivals` renders the stop's current line group with a transparent route
badge outlined in the route colour and white line text. Its two arrival tile
backgrounds are `#181818`. It also shows the stop name and destination. The badge
keeps its existing pixel bounds and dynamic width. It keeps the existing
stop/group pagination cadence. Long countdown labels are reduced to fit their
tiles; normal labels render at double pixel size. The standard renderer remains
the default.

Missing or unavailable arrivals and countdowns above 119 minutes use the shared
`--` placeholder in both layouts. Scheduled arrivals keep the standard
per-arrival amber X; Layout 04 places it at the tile's top-right with a one-pixel
inset. It draws over countdown pixels if they overlap, without changing countdown
size or centered position.

Earlier validation: feed TypeScript check and focused device configuration
tests (7/7) passed; `renderer.cpp` passed a host `g++ -fsyntax-only` check. The
previously reported Worker version `1bfa7540-6b95-4c8a-9980-15228178c27a` and
flash refer to the earlier Big-layout iteration, not the completed 13 December
rollout. The rollout record above supersedes the earlier pending physical
validation statement.
