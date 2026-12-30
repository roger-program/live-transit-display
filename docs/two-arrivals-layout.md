# Device display layouts

## Combined live rollout — 29 December 2026

Built the normal `hub75-live` target from clean `9f0477f` (feature commits `605e875` and `b64e113`) using the repository virtual environment and a temporary copy of the PlatformIO packages. Native tests passed 92/92. The 988,704-byte prototype-0.1.0 image has SHA-256 `323cd6f07250c57b72d86d7c7373b18ba6925312a11bce0c8159edfd7511c5af`. The image checksum and embedded validation hash passed.

Roger ran the guarded flasher in Mac Terminal because sandbox serial access was denied. Device A on `/dev/cu.usbmodem3101` matched the expected USB identity, ESP32-S3, 32 MB flash, partition table and device-auth image. Two fresh 4 MiB factory backups matched. The previous 982,448-byte image matched the retained December 13 digest `a6dd45634e45f578c6adbbf11cd23c0d47e1597f35f65decf2e34cd11b3fd74b`. Esptool verified the application-only write at `0x10000` with flash settings preserved.

At 20:37:26 Madrid the complete 4 MiB readback matched the candidate, erased sector padding and untouched application tail. The full prefix through 0xffff (bootloader, partition table, Wi-Fi NVS and helper) and 0x410000–0x415fff identity bytes matched before restart. Private backups remain in the feed repository’s ignored device-firmware-private/rollout-20261229/device directory.

The panel started enabled, joined Wi-Fi and moved from OFFLINE through CLOCK to Feed OK at 20:37:47 and 20:38:21 against the existing Worker. Both responses reported five stops, 23 arrivals and 17 realtime. No faults were observed. Roger approved Geist in the earlier temporary preview.

**30 December 2026 — physical validation.** Roger confirmed that live Minimal Band and 180° rotation both work on Device A. He also verified that the panel retained 180° rotation after reboot. Account reload and switching back to 0° were not reported separately.

## Display orientation — 29 December 2026

Earlier local validation used 605e875 plus orientation changes before flashing. The final driver walks the existing framebuffer and reverses the output coordinates on both axes at 180°. No second frame or changes to logical layouts, browser artwork, DMA brightness or timing. This covers every live frame, including startup, provisioning, errors, brightness and Layout Lab previews. Standalone offline diagnostic binaries retain their default orientation and do not load account configuration.

Before display initialization, the live application reads the existing transit-light/config Preferences record synchronously, independently of Wi-Fi, clock and credentials. Only the boot parser uses temporary heap space for JSON to protect the smaller setup stack. Missing orientation means 0°. Invalid incoming settings leave the current record intact. The control task compares canonical records, so an old record without orientation matches an otherwise identical 0° response. The existing revision guard, write/readback verification and retry policy apply. The renderer takes layout and orientation together under the same lock each frame.

In live-transit-display, activated the repository .venv and used a temporary PLATFORMIO_CORE_DIR with copies of the installed platforms and packages because the normal cache lock was inaccessible. `pio test -e native` passed 92/92. Coverage includes legacy control and cached data, rejection of malformed values, 0→180→0, stable serialization, brightness, all five layouts, corners, identity and double rotation on asymmetric 64×32 and 7×3 frames. `pio run -e hub75-live` succeeded. RAM 59,892 bytes, flash usage 988,345 bytes, binary 988,704 bytes. SHA-256 `849c5f34ab24b1998b066bff037fe409f8730934341de310dadbf0ee66a49ecd`.

A separate host replay compiled the dc7821f parsers against synthetic control JSON with orientation 180. They ignore the field for the four supported layouts and reject minimal-band. New firmware accepts the documented 5fd877e control shape without orientation. These checks used local source, with no production requests.

### Physical validation after approval

1. Confirm normal appearance and brightness with the existing settings. Startup and live feed retrieval passed during rollout.
2. After approved Worker deployment, save 180° and turn the enclosure upside down. Confirm the next control refresh takes effect without reboot. Check all five layouts, scheduled X, dashes and asymmetric text. Confirm the account reloads 180°.
3. Preview brightness and let it expire. Send asymmetric Layout Lab artwork, check the unchanged browser design against the upright physical result, then stop or let it expire.
4. Cold boot with Wi-Fi absent. Verify the first visible frame, connection errors and provisioning screen stay upright. Restore connectivity, check live data, save 0°, turn the enclosure back and repeat the power cycle. Actual NVS writes and persistence require this hardware check.

## Geist Sans — physical preview, 29 December 2026

Roger provisionally approved the overall appearance of Minimal Band with Geist Sans SemiBold (600) on the enclosed prototype. The temporary Layout Lab preview uses native renderer frames for L2, L7, L3, H16 and T4, including a scheduled 119. No individual glyph checks were reported separately. Live rendering after a flash and physical rotation remain unverified.

For repeat previews, check the panel MAC in the Mac ARP cache with `arp -an | grep -i '80:45:6b:62:61:8c'` from live-transit-feed. The address was 192.168.1.44 during this review and can change.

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

## Minimal Band direction cutouts · 30 December 2026

The approved small arrow is cut out of the route-colour header. Optional Feed v1 group direction values are left, right, up and down. Missing or unknown values leave the band unchanged. The countdown and other layouts remain unchanged. Long labels can suppress the cutout if there is insufficient header space. Direction mapping is owned by the backend and is incomplete for unrecognized destinations.

Native regression tests and the hub75-live build were run locally. No flash or hardware validation has been performed for this change.

## Minimal Band fixed right alignment — 30 December 2026

Implemented the approved option 2 locally. One- and two-digit values use natural Geist ink widths placed backwards from a fixed prime position. Scheduled X follows that position. Placeholders shift six columns right. Three-digit values retain the existing centered compression. The 119′ 119′ simulation fits with a narrow gap.

Native tests passed 94/94 and hub75-live compiled. Candidate SHA-256 `3b437dff267ab3e91362095c92ef83ff509e9e52ebd049d4651671f543e153d1`, 988,992 bytes. The guarded serial preflight stopped at identification with an operation-not-permitted error. No flash write was attempted. Run the guarded rollout from the Mac terminal and review the physical display after a successful readback and boot check.

### Flash and boot verification

Application-only flash completed. Saved readback SHA-256 matched the candidate above, and protected boot, partition, Wi-Fi helper and device authentication regions were unchanged. User-provided boot log on 30 December at 20:27–20:28 Madrid shows panel enabled, Wi-Fi connected, two successful feeds and no faults. Visual spacing on the physical panel remains to be confirmed.

## Minimal Band symmetric half insets — 30 December 2026

Adjusted the countdown centers to 16 and 48 for two 32-column halves. Fixed right-aligned primes and scheduled markers now end at columns 29 and 61. Three-digit runs tighten leading digits to fit the 28-column inset area while retaining full-width units. Placeholders follow the same inset. Native tests cover the outer and central black columns for all displayed minutes. Native 94/94 and hub75-live build passed. No flash performed for this revision.


## FGC scheduled markers hidden — 30 December 2026

At Roger's request, all five layouts now omit the amber scheduled X for stops
whose operator is FGC. The arrival provenance remains intact in the parsed
feed and state. Other operators retain their markers, and unknown provenance
continues to display its question mark. This presentation choice does not
make scheduled times realtime.

Native tests passed 95/95, including pixel equality for FGC scheduled versus
realtime and marker retention for TRAM. The hub75-live build passed. Candidate
SHA-256 `b3014ceb4826ddea79aecf2590ddb4c3887374f0e995b9d6abf07de3a485826f`.
No device flash or production deployment was performed for this change.
