# Device display layouts

The account configuration labels the existing `standard` layout **Detailed**
and `two-arrivals` **Big**. The new `minimal` layout shows the route in a
transparent 1 px route-coloured outline with white text, followed by its next
two countdowns. The route and countdowns share one centered row; stop and
destination names are omitted. It uses the existing stop/group page rotation.
Scheduled arrivals retain their amber X, overlaid at the top-right of that
countdown. Missing or unavailable times use `--`.

The Worker configuration validator, revisioned device control response and
firmware configuration cache now accept and preserve `minimal`. Older or missing
layout settings continue to default to `standard` (Detailed). The renderer,
account chooser and Worker changes are local only; no test/build, Worker deploy,
firmware flash or physical validation was performed for this addition.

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
