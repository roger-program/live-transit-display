# Device display layouts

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
firmware configuration cache now accept and preserve both Minimal keys. Older or
missing layout settings continue to default to `standard` (Detailed). The focused
feed configuration tests passed (5/5); TypeScript and formatting checks passed.
A host C++ pixel check confirmed both 119′ values fit at 2×, equal visible-glyph
padding in both badge treatments, and the scheduled X position. PlatformIO native
tests could not start because sandbox access to `~/.platformio/platforms.lock` was
denied. No deployment, firmware flash or physical validation has occurred.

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

Validation: feed TypeScript check and focused device configuration tests (7/7)
passed; `renderer.cpp` passes a host `g++ -fsyntax-only` check. The latest
PlatformIO build attempt was blocked by sandbox permissions writing
`~/.platformio/platforms.lock`; rebuild in the user's terminal. User reports
Worker version `1bfa7540-6b95-4c8a-9980-15228178c27a` deployed and the preceding
firmware flashed/restarted. The new outline/text treatment has not yet been
flashed or visually checked on the panel.
