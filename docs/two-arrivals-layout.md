# Two-arrival display layout

Local implementation recorded 2026-11-29. The account configuration stores the
optional layout key as `standard` or `two-arrivals`; the existing revisioned
device control response carries that choice alongside brightness settings. Feed
v1 remains unchanged. Firmware defaults older or missing values to `standard`
and caches the selected value with the existing configuration record.

`two-arrivals` renders the stop's current line group with its route-colour badge,
stop name, destination and two countdown tiles. It keeps the existing stop/group
pagination cadence. Long countdown labels are reduced to fit their tiles; normal
labels render at double pixel size. The standard renderer remains the default.

Validation: feed TypeScript check passed; focused device configuration tests
passed (7/7); `renderer.cpp` passed a host `g++ -fsyntax-only` check. PlatformIO
was not available, so the ESP32 firmware build was not verified. User reports
Worker version `1bfa7540-6b95-4c8a-9980-15228178c27a` deployed on 2026-11-29;
no independent smoke/browser check, firmware flash or physical panel validation
has been recorded.
