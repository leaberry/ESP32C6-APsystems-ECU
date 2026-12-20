# Development and architecture

## Build from source

### Default 8 MB build

Name the sketch directory `ESP32C6-APsystems-ECU`. If you downloaded a source
ZIP, rename the extracted folder before opening the sketch. Run commands
from that directory unless a step gives a different location.

The checked-in `partitions.csv` uses the same entries as
`partitions-8mb-ota.csv`. The files have different comments.

1. Install Arduino IDE 2.x.
2. Add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to Boards
   Manager URLs.
3. Install the **esp32 by Espressif Systems** version used in the
   [build workflow](.github/workflows/build.yml).
4. Follow the library installation steps in that workflow, including the
   sunMoon include change on Linux. The three Git clones follow their default
   branches. Record their commits when comparing two builds.
5. Open `ESP32C6-APsystems-ECU.ino` and select the board or **ESP32C6 Dev
   Module**.
6. Select **Flash size: 8 MB**, **Partition Scheme: Custom**, **USB CDC On Boot:
   Enabled**, and leave **Zigbee Mode: Disabled/default**.
7. Upload and monitor at 115200 baud.

Do not enable ZCZR/ZBOSS. The native APsystems transport requires exclusive
ownership of the C6's IEEE 802.15.4 callbacks.

### 4 MB USB-only build

Make a separate copy of the sketch directory with the same name under a
different parent. In that copy, replace `partitions.csv` with
`partitions-4mb-noota.csv` and select 4 MB flash. The board has one factory
application and no OTA slot.

| Flash | Application layout | Web OTA | SPIFFS |
|---|---|---:|---:|
| 8 MB default | two 3 MB OTA slots | yes | about 1.85 MB |
| 4 MB alternative | one 3.375 MB factory image | no | about 488 KB |

CI substitutes each named partition file and packages the variants separately.
Compare the application binary size with the app slot in the selected partition
table. The Arduino CLI can report a 16 MiB maximum for either custom layout. See [BUILD-VERIFIED.md](BUILD-VERIFIED.md).

### Local Windows helpers

Open PowerShell in the sketch directory. These helpers expect ESP-IDF 5.5
under `C:\Espressif`. Extract one matching release bundle under `.\artifacts`
or pass the merged image path with `-Image`. Replace `COM7` with your port.

**First installation erases the board.** For an existing ECU, follow the
[application-only upgrade instructions](README.md#upgrade-without-losing-settings-or-data).
Even with `-SkipErase`, a merged image can overwrite saved data.

```powershell
.\tools\Flash-Firmware.ps1 -Variant 8MB -Port COM7
.\tools\Serial-Monitor.ps1 -Port COM7
```

For built-in USB-JTAG debugging, connect the native USB/JTAG port. The
debugger expects one matching 8 MB ELF under `.\artifacts`. If you built
locally, pass the matching file path with `-Elf`.

```powershell
.\tools\Debug-ESP32C6.ps1
```

## Architecture

### From a radio reply to a reading

1. `POLL_SCHEDULER.ino` starts a round. `ZIGBEE_A_TRANSPORT.ino` uses the
   ESP32-C6 radio, reassembles fragments and matches replies by serial.
   The adapter still supplies the frame layout the decoders expect.
2. `ZIGBEE_POLLING.ino` accepts each responder once per fleet round.
   `AAA_DECODE.ino` converts the change in Wh over inverter time to watts.
   The first reading after restart or a counter reset sets the baseline.
3. `ENERGY_HISTORY.ino` credits production. `LEGACY_MQTT.ino` formats the
   legacy message. `LEGACY_PUBLISH.h` keeps the latest message per slot in
   RAM and drains after the round. A failed connection waits 30 seconds
   before the next automatic attempt. Intermediate readings can be replaced.
4. `SUNSPEC_MODBUS.ino` copies a completed bank under a short lock before
   writing to the socket. MQTT and SunSpec both check sample age and serial.
   Home Assistant has a separate client and retained energy ledger.

### Who can change an inverter

`OPERATION.h` holds one pending or running operator command. A producer
reserves it, copies the target serial, slot and arguments, then publishes it.
`dispatchCommands()` checks the identity again before execution. Competing
requests get a busy response. The loop releases the reservation on completion
or cancellation. Editing the roster also requires the state lock used by the
poller. The editor builds each response with a request-local slot.

`PollWait` releases the state lock during the receive wait and retry delay.
The poller sets `pollWaiting` under that lock before releasing it. A roster
edit checks both conditions so a reply cannot land in a different slot.
The poller reacquires the lock before decoding replies or updating counters.

### Updating firmware and restoring settings

The web server pauses one authenticated request for a daily save, settings
restore or OTA preparation. The main loop takes the request between radio
transactions, checks that the client is still connected and reserves the
operation slot. Requests still waiting after 30 seconds fail when the loop
next checks them. A second simultaneous maintenance request gets HTTP 409.

For an 8 MB OTA update, send `POST /firmware/prepare?saveToday=1` with
`X-ECU-Prepare: 1`. After saving any current production the ECU returns a
single-use ticket. Start the authenticated multipart upload to
`/firmware/upload?ticket=<ticket>` within 15 seconds. The reservation
prevents another poll during upload. An unused ticket expires automatically.
On disconnect the handler aborts an unfinished write and releases the slot.
Only a complete request can select the new boot image.

Older clients can still post the file directly with `?saveToday=1`. They
can receive HTTP 409 during a radio transaction. Use the two-step flow to
wait before sending a file. Never replay an upload automatically after an
ambiguous network failure.

`STAGED_UPLOAD.h` lets one request write a temporary file. A disconnect
discards it. The completion callback checks the final length before attempting
a history restore or grid profile replacement. `DURABLE_FILE.h` keeps the
previous file available across the two renames needed on SPIFFS.

The ZNP-to-native operation map is in [PORTING-NOTES.md](PORTING-NOTES.md).
Security analysis is in [SECURITY-AUDIT.md](SECURITY-AUDIT.md).

## Release automation

Every push and pull request builds separate `4mb-noota` and `8mb-ota` bundles.
Each contains application and merged images, bootloader, partition image,
checksums and `BUILD-INFO.txt`; the 8 MB bundle also contains the ELF file.
Artifacts are retained for 30 days. A pushed tag beginning with `v` publishes
the same outputs as a permanent GitHub Release.


## Energy accounting

| Data | Owner and persistence |
|---|---|
| ECU_ID and radio identity | Device settings and learned peers. An ECU_ID edit takes effect after restart. |
| Inverter serial and slot | Inverter files. Deleting a slot moves the last unit into it. Recheck any clients that address slots. |
| Remembered power limits | Preferences (NVS). Web and legacy MQTT commands update the saved target. Home Assistant commands affect RAM only. Startup reads saved targets without sending them. |
| Completed local days | `/energy-days.bin` on SPIFFS. History backup downloads this journal. |
| Today's Wh | RAM until a manual or OTA checkpoint in `/energy-today.bin`. Restoring history clears the checkpoint. |
| Hourly buckets and operating statistics | RAM only. Restart or restore clears them. |
| Detailed power graphs | RAM until midnight UTC, then a bounded local archive. See [graph retention](POWER-GRAPHS.md). |
| Home Assistant milliwatt-hours | RAM plus the broker's retained energy message. Back up the broker independently. |

The site total includes completed days, totals awaiting a write and today's
production. A restart can lose unsaved energy. Per-input energy counters come
from the inverter and can wrap or reset. The ECU credits their increments.

The reader accepts older 48-byte records alongside 160-byte `APS2` records.
Old records depend on slot order. Before changing ownership, the ECU stamps
them with the current serials, checks the staged copy and activates it.
If storage is too low, the edit stops. Keep matching settings and history
backups when migrating. Older readers cannot parse the new records.

At local rollover the journal can hold up to seven completed days in RAM
while flash is unavailable. Failed writes retry after a minute. Pending days
are absent from downloads until saved. If all seven slots fill, rollover waits
for space. A backward clock adjustment keeps the open day until the clock
catches up. The ECU never reopens a completed date.

Use `/api/energy/hourly?inv=N` for an inverter or `inv=-1` for the fleet.
`/api/energy/days?limit=90` includes today. The CSV at
`/api/energy/history.csv` includes a `retired_wh` column. Only the binary
journal from `/energy/backup` can be restored.

## ECU identifier initialization

At boot, an ECU still using the legacy default `D8A3011B9780` generates and
saves a random 12-digit hexadecimal identifier **only if no pairing data is
present**. A custom or previously generated identifier is preserved. The
generated ID is not a secret and requires no cryptographic randomness.

The check covers all nine inverter slots, interrupted pairing files, and the
saved radio-peer table, including orphan peers. Malformed or unreadable pairing
records also preserve the current ID. The firmware saves and reads back the
new configuration before activating the ID; failed writes leave the active ID
unchanged. Interrupted file replacement can recover the previous configuration.

`ECU_ID` is used in inverter pairing, polling and control messages, determines
the operational PAN, and is exposed as the SunSpec ECU serial number. Existing
paired installations using the default retain it to avoid requiring re-pairing.
The legacy MQTT client ID remains derived from the board MAC; the separate
Home Assistant client ID uses ECU_ID. Identity initialization
happens before radio or web startup, and subsequent boots reuse the saved ID.

Developer check: `python3 tools/test_ecu_identity.py` requires g++ and ArduinoJson
headers. Set `ARDUINOJSON_INCLUDE` to the library's `src` directory if it is not
under `~/Arduino/libraries/ArduinoJson`.


The compatibility `get.Data` HTTP interface remains available. New UI/API code
uses lowercase routes under `/api`.


## Verified pairing and optional trace

`PAIRING_FALLBACK.ino` handles encrypted-default DS3-family units using a bounded discovery,
assignment, AES-first/plaintext verification flow. `PAIRING_SESSION.h/.ino`
owns functional reception in 332 bytes on the host. Complete replies remain
separate from optional packet retention; validation uses the production telemetry
checks. Assignment and verification traffic stays under the pairing receive owner,
with no premature peer learning or telemetry publication.

`PAIRING_TRACE.h/.ino` replaces the old raw-frame array with one bounded capture
(8,592 bytes on the host, compile-time limit below 10 KB). It records named stages,
transmit payloads/results, first/latest related frames, first two/latest two ASDUs,
verification reasons, omissions, and save/restoration results. It never writes
packet traces to flash. A streamed administrator download holds a read lease;
new pairing proceeds with recording skipped while that lease is held. Functional
pairing never waits for a logger or consumes trace samples as verification state.

The tagged auto/AES/plain mode occupies the previous bool/padding in the 52-byte
inverter record. Untagged records use legacy serial-based selection. Same-serial
settings edits and settings backups preserve the mode; changing serial resets it.
No ECU identity, inverter slot order, or unrelated peer is changed. The ordinary
pairing audit remains the existing bounded persistent metadata format.

See [pairing and log collection](PAIRING.md) for the user workflow.
