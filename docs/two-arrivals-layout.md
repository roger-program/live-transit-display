# Device display layouts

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
