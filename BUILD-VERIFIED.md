# Build and hardware verification

## Verification index

See [Limitations](LIMITATIONS.md) for the current hardware checklist. The dated
entries below describe the build tested at the time.

| Feature or release | Evidence |
|---|---|
| v1.5.2 | [DS3 polling and MQTT login](#ds3-polling-and-mqtt-login-2026-12-23) |
| v1.5.1 | [Combined release build](#combined-release-build-2026-12-20) |
| v1.5.1-maint1 | [OTA and settings during polling](#ota-and-settings-during-polling-2026-12-20) |
| [Issue #44](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/44) | [Waveshare antenna selection](#waveshare-esp32-c6-zero-b-antenna-2026-12-18) |
| [Issue #43](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/43) | [MQTT handshake on hardware](#mqtt-handshake-on-hardware-2026-12-20) and [MQTT memory recovery](#home-assistant-mqtt-memory-recovery-2026-12-18) |
| v1.5.0 | [Graph migration](#graph-migration-2026-12-12) and [first local images](#v150-local-build-2026-12-11) |
| Local review branch based on v1.4.21 | [Storage, commands, telemetry and documentation](#local-review-branch-2026-12-11) |
| v1.4.21 | [Retained MQTT data](#retained-mqtt-checkpoint-recovery-and-diagnostics-2026-11-18) and [graph file handling](#missing-graph-files-and-spiffs-directory-fallback-2026-11-16) |
| v1.4.20 and QT2 | [Daylight report](#qt2-daytime-reporter-verification-2026-10-27) and [DC calibration](#qt2-dc-calibration-fixtures-2026-10-25) |
| Power limits and pairing | [DS3 readback](#issue-30-follow-up-ds3-readback-metadata-2026-10-14) and [pairing fallback](#issue-25-clean-ds3-transport-fallback-2026-09-29) |
| Polling and logging | [YC600 and QS1](#issue-24-yc600qs1-checksum-regression-2026-09-22) and [flight recorder](#integrated-recorder-and-clear-logs-action-2026-09-21) |
| v1.4.14 | [Issue 17](#issue-17-reporter-verification-2026-09-16-v1414) and [issue 11](#issue-11-reporter-verification-2026-09-13-v1414) |
| Setup and recovery | [Settings restore](#settings-backup-and-restore-2026-09-12), [ECU identity](#guarded-ecu-identity-generation-2026-09-12) and [live hardware](#live-hardware-evidence) |

## DS3 polling and MQTT login (2026-12-23)

We installed the 8 MB OTA build from `06b70f1` on a running ECU with three
DS3 inverters. The test build still displayed v1.5.1. The only firmware
change for the release was the version string.

The first readings after restart matched all three daily and lifetime
checkpoints. The settings, 134 completed days and 30 saved graph files
matched the backup. The first poll showed zero watts. The next three polls
returned power from all three inverters. Modbus TCP reported 472 W for a
dashboard total of 471.8 W and matched each lifetime counter exactly.

### Radio address recovery

Single-frame and reassembled poll replies now save the inverter's network
address after the ECU validates the telemetry and matches the serial number.
A paired inverter can answer another inverter's broadcast even if its radio
address is missing. Manual polls still accept only the selected inverter.

Host tests cover a captured QS1 payload, a relay with a different MAC address,
same-network address changes, conflicts, duplicate replies and failed writes.
The tests use a simulated peer store. The DS3s kept their existing addresses
across the restart. We haven't tested recovery of a missing address or a
relayed QS1 reply on live hardware.

### Legacy MQTT login

The Domoticz client and the temporary broker test now use the same one-millisecond
wait as Home Assistant when no login reply is ready. Host checks exercise the
production login paths with a simulated socket, including refusal, timeout,
reconnect and subscription failure. The existing broker timeouts, topics and
payloads are unchanged.

The ECU's connection test accepted a login reply after 300 ms, reported an
authorization refusal and then accepted a reply after one second. We used
a temporary listener with test credentials. Both MQTT clients stayed disabled
on this installation, so we haven't verified delivery to a live Domoticz server.

## Combined release build (2026-12-20)

We installed the locally compiled 8 MB v1.5.1 application over v1.5.1-maint1
using the two-step OTA endpoint with the daily save enabled. The first
upload succeeded. The three daily totals and all three lifetime counters
matched the checkpoint on restart. The settings payload, 30 saved graphs
and 131 completed days matched the pre-update backup. The collector read
zero at startup, then reported the same 1,139 W as Modbus TCP a minute later.

The administrator could see the Waveshare ESP32-C6-Zero-B option. We kept
the existing antenna settings. A read-only account could open the dashboard.
The admin menu and pairing trace returned HTTP 403 with a link back to the
dashboard. MQTT stayed disabled on this installation after its earlier
isolated broker tests.

Both layouts built with Arduino-ESP32 3.3.8 and passed image and partition
checks. All 34 Python and 10 JavaScript suites passed on the combined source.
GitHub Actions builds the downloadable files separately from the release tag.

## OTA and settings during polling (2026-12-20)

We installed v1.5.1-maint1 over v1.5.1-test43 on an 8 MB ESP32-C6 with
three inverters and a 45-second polling interval. We then used the new
two-step endpoint to install the same image again. Both updates kept the
daily save enabled. The second preparation started during a live poll, took
1.50 seconds and accepted one upload. The ECU accepted the image about
35 seconds after issuing the ticket. The 15-second deadline applies only
to starting the upload.

- A separate daily save submitted during a poll succeeded in one request
  after 1.91 seconds. A competing preparation got HTTP 409. The ECU released
  an abandoned ticket automatically and accepted another save.
- An unconfirmed settings restore submitted during a poll reached the
  confirmation check. The ECU rejected it as expected. We tested applying
  a confirmed restore and handling a failed checkpoint on the host.
- Both restarts restored all daily and lifetime counters exactly. All 30
  saved graphs, 131 completed daily records and the settings payload matched
  the backup. One HTTP connection timed out during the graph comparison.
  Reading the remaining files more slowly succeeded without another reboot.
- Modbus TCP reported all three inverters again. The collector missed one
  sample per restart. The live graph and hourly buckets restarted as expected.

We ran the v1.5.0 upload handler separately with a competing thread holding
the state lock. With the daily save enabled it returned HTTP 409 before
starting the writer. With a free lock it saved and uploaded. Skipping the
save bypassed the lock in that version, so use that fallback only after
confirming a separate checkpoint.

Both flash layouts built with Arduino-ESP32 3.3.8. The images passed the
segment checksum, digest, partition and slot-size checks. All 34 Python
and 10 JavaScript suites passed. Host tests covered missing replies, retry
delays, concurrent roster edits, lost MQTT connections, interrupted uploads,
ticket reuse and timer rollover. We didn't interrupt a physical flash write,
disable an inverter or apply a settings restore to the production ECU.
The 4 MB build was compile-tested only.

## MQTT handshake on hardware (2026-12-20)

We tested v1.5.0 and v1.5.1-test43 on the same 8 MB ESP32-C6 with three
inverters. A TCP relay recorded MQTT packet timing between the ECU and an
isolated Mosquitto 2.1.4 broker. An independent subscriber checked the data.

On v1.5.0 the broker test passed. Mosquitto also accepted all 20 attempts
from the Home Assistant client and sent a successful CONNACK each time.
The ECU disconnected after about two seconds without subscribing.

With v1.5.1-test43 the first login took 232 ms. The client subscribed to four
topics and published its online status, discovery documents and live readings
for the fleet and all three inverters. The individual readings matched Modbus
TCP, and both interfaces reported 1,068 W for the fleet.

- The ECU reconnected after a TCP refusal and completed login with a 2.4 s
  delay on CONNACK.
- With CONNACK withheld, diagnostics showed zero bytes and state `-4` after
  about five seconds. Saving today's energy during that wait took 0.35 s.
- On the next retry the ECU connected in 113 ms. Retained energy recovery
  completed and the counters continued to advance.

Both flash sizes built with Arduino-ESP32 3.3.8. All 34 Python and 10
JavaScript test suites passed. The new OTA lock retry ran in host tests.
The device used the v1.5.0 upload handler to install the test image.

This test covered the MQTT messages sent to Home Assistant. We didn't run
Home Assistant itself or isolate which individual firmware change fixed the
disconnect.

## Waveshare ESP32-C6-Zero-B antenna (2026-12-18)

[Waveshare's board guide](https://docs.waveshare.com/ESP32-C6-Zero-B?variant=ESP32-C6-Zero-B)
identifies the ceramic antenna as the default. In the lower left of the
[schematic](https://files.waveshare.com/wiki/ESP32-C6-Zero-B/ESP32-C6-Zero-B.pdf),
GPIO7 drives V1 through R14. R12 pulls V1 to ground and R9 is unpopulated.
The default LOW selects the onboard antenna (J2, RF1). HIGH selects the
IPEX 4 connector (ANT1, RF2). There is no separate enable GPIO.

Host tests checked that startup drives only GPIO7 for this preset and leaves
the pins alone in Unmanaged mode. Settings tests restored both selections
and rejected backups with conflicting wiring. The form test covered all 18
combinations of mode, board and enable checkbox.

We haven't measured GPIO7 or tested reception on a physical Zero-B. To
check the radio, keep the board and access point in fixed positions, attach
a suitable external antenna and compare Wi-Fi RSSI and inverter polling
after restarting with each selection. The preset alone doesn't establish
the cause of the intermittent slow pages or HTTP 401 responses in issue #44.

## Home Assistant MQTT memory recovery (2026-12-18)

The new host test reproduced a permanent disconnect on v1.5.0 when the
ECU couldn't allocate its MQTT buffer at startup. With the fix, the test
forced two allocation failures across a timer rollover and a Wi-Fi outage.
The client connected on the next 30-second retry. It added 1.25 Wh counted
in RAM to the broker's 4 Wh and still reported 5.25 Wh after reconnecting.

All 34 Python and 10 JavaScript suites passed. A separate host run used
PubSubClient's `setBufferSize` with simulated allocation failures under
AddressSanitizer and UndefinedBehaviorSanitizer. Both the 4 MB and 8 MB
layouts compiled with ESP32 core 3.3.8. The partition tables matched the
release layouts.

These tests used an in-memory broker. We haven't tested recovery on an
ESP32-C6 with a live broker or confirmed what caused issue #43.

## Graph migration (2026-12-12)

Both layouts compiled with ESP32 core 3.3.8. The revised 8 MB application
is 1,684,432 bytes and uses 119,048 bytes of static globals, 16 more than
the first build. Its SHA-256 is
`4babbf4ba32cf6985d6865daf2feb47e31a05b05c38a63888c598d8f573c14d9`.

All 34 Python and 10 JavaScript suites passed. The graph adapter also
passed AddressSanitizer and UndefinedBehaviorSanitizer. A 30-day fixture
exercised legacy reads, nightly conversion, normal aging and repeat runs.
The tests simulated low RAM, a full partition, a failed write, a failed
rename, corruption and changed inverter identities. They cannot establish
physical power-loss behavior on SPIFFS.

## v1.5.0 local build (2026-12-11)

The release build uses the reviewed firmware at `2cc762c` with the version
and stylesheet URLs updated to 1.5.0. All 34 Python checks and 10 JavaScript
checks passed. Both named layouts compiled with ESP32 core 3.3.8. Each
application occupied 1,683,296 bytes on disk and used 119,032 bytes of
static globals. Both generated partition tables matched the corresponding
v1.4.21 release files byte for byte.

The 8 MB image contains `ESP32C6-ECU_v1_5_0`. It fits both 3 MiB OTA slots.
Espressif's image inspection verified the chip, flash size, checksum and
validation hash. The embedded ELF hash matches the saved debug file.
The local 8 MB application SHA-256 is
`afa58ec6ef729a86a8054905c574dbc175825436634f8dc667abbe8003c9813e`.

These checks cover the local files only. No controller was contacted or
flashed. See the [upgrade notes](release-notes/v1.5.0.md) before testing.

## Local review branch (2026-12-11)

The review build at `2cc762c` kept the v1.4.21 version string. Use the
Git commit to distinguish it from the published release.

All 34 Python checks and 10 JavaScript checks passed locally. Host tests
covered short writes, recovery between renames, invalid and duplicate dates,
a backward clock change, slot deletion, old journal conversion, conflicting
commands, interrupted uploads, incomplete fleet readings and a disconnected
broker during multi-inverter polling. The MQTT tests also used the installed
PubSubClient 2.8 packet reader and writer.

The local builds use ESP32 core 3.3.8. The installed Git dependencies were
AsyncTCP `fd296a703104463c841d8711de3d5f63ea8ffb14`, ESPAsyncWebServer
`d009eff9ee94f92beccdf5812d89ec79aa44a6c1` and sunMoon
`e4683ff1cee241e775fe8923e90ef18533ab8e73` with the same `Time.h` removal
as CI.

Both layouts compiled. Each application binary was 1,683,312 bytes with
119,032 bytes of static globals. The generated 8 MB table has two 3,145,728-byte
slots at `0x10000` and `0x310000`. The 4 MB table has one 3,538,944-byte
factory slot at `0x10000`. Both images fit. The CLI's reported 16 MiB
maximum does not represent the available slot space.

The local link check resolved 101 links in 23 Markdown files. All five
Home Assistant YAML snippets parsed. The five power sensor examples map
`-32768` to unknown. This was a syntax and configuration check only.

No board was flashed. Physical power interruption, USB recovery, real grid
writes, radio timing, live broker persistence and Home Assistant behavior
still need hardware or integration tests. The earlier USB documentation edit
also involved no USB writes or power-loss tests.

## Retained MQTT checkpoint recovery and diagnostics (2026-11-18)

The reporter confirms that the history warning disappeared on the latest
build. Their attached warning report identifies the November 15 firmware;
its missing-file failures increase in multiples of the 25 unused graph slots.
That matches the SPIFFS missing-path bug fixed on November 16. No further
graph change is indicated by these attachments.

The MQTT energy attachment contains 257 bytes with a retained PUBLISH header
byte (`0x31`) replacing the final JSON brace at offset 256. This matches the
previous sender's partial-write corruption. The fixed sender prevents that
packet failure, but the broker can still retain an older malformed checkpoint.
The ECU rejects it, blocks energy updates and reports energy unavailable.
Restarting Home Assistant or clearing its statistics cannot change that
checkpoint.

The regression uses synthetic identifiers and counters with the same packet
length and damaged byte. It runs the production recovery functions against an
in-memory broker, checks that repeated reconnects remain blocked without
overwriting the bad checkpoint, and verifies both recovery paths:

- Restoring a valid checkpoint and reconnecting preserves the counters and
  credits subsequent production exactly once.
- An explicit empty retained publish followed by an ECU restart creates a new
  baseline and resumes increments. Deletion alone leaves the session blocked;
  reconnecting without a restart preserves the old RAM baseline. Other topics
  remain intact.

MQTT fleet/inverter state now includes `energy_status` and `energy_error`.
The diagnostic report includes the recovery status, checkpoint topic, failure
reason, last non-probe payload size and whether a checkpoint was recovered.
Tests cover malformed JSON, invalid checkpoint contents, oversized input and
the status transitions through recovery and acknowledgement. Payload contents
and credentials are not copied into these diagnostics. Existing failure guards
remain in place; the firmware never clears a checkpoint automatically.

All 30 Python and ten JavaScript suites pass. MQTT packet and retained-counter
tests pass AddressSanitizer and UndefinedBehaviorSanitizer. Both firmware
layouts compile with ESP32 core 3.3.8, using 1,678,412 bytes of program storage
and 110,320 bytes of static globals. Flash headers, partition maps, application
slot capacity and staged firmware sources pass local checks. The recovery procedure is in
[HomeAssistant.md](HomeAssistant.md#reset-a-corrupt-mqtt-energy-checkpoint).
No production ECU or real broker was changed. Physical broker recovery and
network-failure behavior remain unverified for this revision.

## MQTT partial writes, service status and remaining warning (2026-11-17)

The reporter confirmed that new graph readings no longer have gaps. Their
Home Assistant log contains a 610-byte malformed state payload with another
MQTT PUBLISH header at payload byte 512. A local short-write reproduction
matched the logged payload byte for byte. This establishes a sender failure
path; the network condition that triggered the reporter's failure is unknown.

Home Assistant publishing now closes TCP before resetting the MQTT client if
a packet header or body cannot be written completely. No MQTT DISCONNECT or
subsequent publish is appended to an unfinished packet. The same handling
covers text publishes and failed subscription/probe setup. Existing reconnect
backoff and retained-counter recovery remain in use; pending energy is not
reset. Domoticz publishing and Modbus are unchanged.

The packet regression compiles the installed PubSubClient publishing methods
with the production HA writer and a transport that injects short writes at
every byte position. It checks exact packet bytes, TCP-close order, blocked
publishes until reconnect, successful reconnect, text publishes and size
limits. Counter tests preserve the previous retained checkpoint after a failed
write and recover the pending increment exactly once. System information now
shows separate Home Assistant and Domoticz MQTT rows, tested across enabled,
disabled, connected and disconnected combinations. The previous single row
reported only the Domoticz client.

All 30 Python and ten JavaScript suites pass. The packet and retained-counter
tests also pass AddressSanitizer and UndefinedBehaviorSanitizer; the packet
test fails against the previous sender. Both local layouts compile with
ESP32 core 3.3.8, using 1,676,948 bytes of program storage and 110,304 bytes of
static globals, leaving 217,376 bytes before runtime allocations.

### History-warning analysis

The latest comment has no fresh graph status, raw archive or firmware build
timestamp. The screenshot shows about 22 hours of uptime; the November 16
missing-file build was packaged at 20:59 UTC, less than 16 hours before the
screenshot's stated time on November 17. This suggests an older installed
image, although a stale retained uptime value could also explain it. The
unchanged v1.4.20 version label alone cannot identify the build.

The missing-file regression still passes with the SPIFFS directory fallback.
A further test confirms that a single injected read failure leaves the last
warning visible after a successful day read and status refresh, with no new
failure counted. The warning is historical until it is reset by the existing
settings/day-rollover behavior; it is not a live assertion that every retry
failed. Actual empty/truncated files and CRC failures remain possible and are
still reported. No warning is suppressed and no archive is erased by this
revision. A current diagnostic report and two graph status responses around a
refresh of the affected range are needed to distinguish an older build, an
earlier transient failure and an ongoing saved-file error. Compare the last
failure's reason, filename, timestamp and count, then export the named file if
the error recurs on the current build.

The attached MQTT log covers November 15-16 and shows `energy_valid:false`.
It does not include the retained energy checkpoint or establish the counter's
current recovery state. The sender fix prevents this malformed-packet path;
it does not certify that Solar energy is now available on the reporter's ECU.
No production update or physical network-failure test was performed.

## Missing graph files and SPIFFS directory fallback (2026-11-16)

The reporter's follow-up supplied a status response with `seek_failed`, zero
bytes, `/graph-4.bin` and a failure count of 297. The attachment named
`graph-4.bin` contained that JSON response, not a raw archive. The diagnostic
trace was from the November 12 build, while the newer status included the
November 15 diagnostic fields. These attachments do not establish whether the
sampling fix resolved gaps in newly collected readings.

Arduino's SPIFFS reader can return a valid directory handle for an absent
path. That handle has size zero and rejects seeks. The graph adapter previously
treated it as a saved file. Modeling that behavior reproduced the reported
51,912-byte layout and 297 false failures after eleven scans of 27 missing
slots. The test filesystem previously returned an invalid handle for every
missing path, so it missed this behavior.

All graph file reads now close directory handles and treat them as absent.
The regression exercises status refresh, missing-day requests, raw downloads
and nightly maintenance with the SPIFFS fallback enabled. Missing days do not
raise warnings; genuinely empty or corrupt files still raise diagnostics and
remain available for export. The tests also check that reading status or
requesting a missing day performs no writes. Existing retention, recovery,
sampling and storage-failure tests run against the corrected filesystem model.

All 28 Python and ten JavaScript suites pass, and the graph adapter passes
AddressSanitizer and UndefinedBehaviorSanitizer. The regression fails against
the previous firmware code. No reporter logs or device identifiers are included
in the tests. The file format, storage budget, polling, energy accounting and
Modbus/MQTT reporting code are unchanged. This revision has not been installed
on production or verified on physical SPIFFS storage.

Both local layouts compile with ESP32 core 3.3.8: 1,676,316 bytes of program
storage and 110,304 bytes of static globals, leaving 217,376 bytes before
runtime allocations. Both images pass flash-header, partition-map, application
slot capacity and staged-source checks.

## Graph sampling and saved-file diagnostics (2026-11-15)

The reporter's PR #41 screenshot shows two-minute buckets, gaps in combined
power, and a saved-history validation warning. The previous elapsed-time
sampling gate reproduced five recorded samples from ten successful two-minute
polls with one second of arrival-time variation. Ninety-second polling also
left avoidable holes in two-minute buckets.

The graph now retains the latest successful value in each fixed bucket and
uses one UTC start timestamp for each fleet poll. Host tests cover 45-, 90-,
120- and 300-second polling, timing jitter, replies crossing bucket boundaries,
missing inverter responses, backward clock changes and a round crossing UTC
midnight. Empty buckets stay empty; values are never copied into later buckets.
The scheduler's cadence and radio commands are unchanged, and graph sampling
still performs no filesystem writes.

The saved-file failure has not been reproduced from the screenshot alone.
The actual storage adapter passes a 40-day two-minute-history simulation,
including nightly saves, reopening each retained file, compaction, expiry and
restart with files intact. Injected read failures, CRC corruption and truncated
files produce distinct diagnostics; valid neighboring files remain readable.
Existing file encoding and the 192 KiB archive limit are unchanged.

`/api/graph` now reports the last validation failure's file, reason, byte count,
UTC time, header day/step and expected/computed CRC. Read failures are no longer
described as proof of damaged data. Existing invalid headers can be diagnosed
on status refresh; CRC failures are recorded when the day is read or during
the nightly scan. A skipped-busy counter exposes telemetry omitted during lock
contention. The administrator-only `/api/graph/file?slot=N` endpoint exports
the original archive bytes without validating away the evidence. Tests cover
invalid slots/path traversal, missing files, response-creation failure and
route authorization/order. This export has not been exercised on hardware.

All 28 Python and ten JavaScript suites pass. The extended adapter tests also
pass AddressSanitizer and UndefinedBehaviorSanitizer. Graph rendering, explicit
confirmation, failure handling and recovery checks remain passing. The graph
script URL is versioned again so existing browsers load the updated text.

Both final local layouts compile with ESP32 core 3.3.8: 1,676,184 bytes of
program storage and 110,304 bytes of static globals, leaving 217,376 bytes
before runtime allocations. Flash-size headers, partition maps, application
slot capacity and the staged firmware source were verified for both layouts.

These follow-up changes were tested locally; the production ECU was
not updated. The reporter's file and diagnostics are still needed to identify
their warning's cause. The November 12 hardware results below apply to the
earlier build, not this revision.

## Optional power history validation (2026-11-12)

This work is based on v1.4.20 (`15b48ae`) and addresses the detailed production
graph requested in [Issue #40](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/40).
Host C++ checks used g++ 11.4.0; firmware builds used ESP32 core 3.3.8.

All 28 Python host suites and ten JavaScript suites pass, including clock,
Home Assistant recovery, polling, pairing, settings and power-control checks.
The day endpoint precedes the status endpoint to prevent parent-route
shadowing; the route audit passes.

The production history adapter passes its filesystem fault-injection suite
with g++ and with AddressSanitizer and UndefinedBehaviorSanitizer. Coverage
includes sampling cadence, retention tiers, weighted averages, missing data,
CRC rejection, full storage, failed writes/renames, recovery, inverter identity
changes, a 40-day retention run, disabling and low-memory refusal. These tests
use a fake filesystem and do not establish physical flash durability.

JavaScript checks pass for SVG rendering, gaps versus zero readings, range
clipping, singleton points and the administrator-only settings route. The
control suite runs the production script with a fake DOM and HTTP responses.
It covers tap inspection, Cancel/Escape without a POST, explicit clearing,
queued changes, duplicate-action refusal, 401/500 save errors, status failures,
missing days, empty history, storage warnings, network failures, ten-second
timeouts and recovery through Refresh.

The full Energy history page was loaded in a browser against a loopback-only
HTTP fixture using simulated readings. Desktop rendering and 320/390-pixel
layouts fit; range/source selection and refresh work. Browser checks also
verify initial 503 feedback, recovery, missing-day warnings, empty history,
and a storage-failure message. Horizontal graph scrolling reached 337 pixels,
and inspecting a point after scrolling updated its timestamp and reading.
The graph now allows both touch-scroll directions and handles pointer-down
events for taps. Physical touchscreen gestures remain untested.

Clearing uses an on-page panel with Cancel and Turn off and clear buttons.
Interactive browser checks pass for Cancel and Escape without a settings
request, initial focus on Cancel, focus restoration, queued clearing,
completion and re-enabling. The panel fits at 320 pixels. The fixture recorded
exactly one successful disable request and one enable request; daily energy
totals stayed visible throughout.

Browser checks also pass for 401/500 settings failures, ten-second timeouts
on both settings and status requests, connection loss and recovery through
Refresh. Failed saves leave the graph visible and block further changes until
status is refreshed. Refresh remains visible when history is off or unavailable.
Mobile screenshots were saved locally. These checks use simulated HTTP data;
they do not establish device-side authentication, flash writes or recovery.

Both final firmware builds pass with pinned ESP32 core 3.3.8: 1,673,322 bytes
of program storage and 110,232 bytes of static globals each, leaving 217,448
bytes before runtime allocations. The 4 MB build was staged separately; the
repository's default 8 MB partition map is unchanged. Both application images
are 1,673,424 bytes. Their flash-size headers and generated partition tables
match the named layouts, and each image fits every application slot in its
layout. The staged firmware source matches the final working tree.

The builds and browser checks above preceded the authorized production OTA
test below. Physical flash wear, interrupted writes, filesystem GC latency
and low-heap behavior remain hardware tests.
MQTT, Home Assistant accounting, Modbus, decode/publish code and partition maps
have no source changes; the graph hook only observes accepted telemetry.

## Optional power history production deployment (2026-11-12)

The user authorized an application-only OTA upgrade of the production 8 MB
ESP32-C6. The installed candidate reports `ESP32C6-ECU_v1_4_20`, build
`Nov 12 2026 14:59:38`; application SHA-256 is
`4ae2d77c713f635ee4fbe2857c1d994092b5ec0d55bca4fd33a63173bb50d343`.
Its partition table matches the prior official v1.4.20 image byte-for-byte.
Settings, energy history and hourly snapshots were backed up privately, and
the matching prior release application was retained for rollback.

All exported settings, identity, slot order, learned peers and power limits
were preserved. The 12,632 Wh current-day checkpoint restored exactly across
the controlled restart. Finalized history and the existing crash dump remain
byte-for-byte unchanged. Hourly RAM statistics restarted as designed. Clock,
hostname and web endpoints passed their checks.

Three plaintext DS3 inverters passed a 394.4-second observation with ten
distinct successful readings each. Polling remains at 45 seconds; maximum
response gaps were 46 / 46 / 45 seconds. No unexpected restart occurred, and
minimum free heap was 145,048 bytes. SunSpec units 1 through 4 passed 244 reads
on one persistent TCP connection, alternating FC03 and FC04. Power and energy
matched bracketing HTTP telemetry; energy counters never decreased. Address
bases 0, 40000 and 40001 also passed before and after the update.

Graph recording was left off for this initial test, matching the default.
The recording-on test follows below. Overnight graph persistence, downstream
dashboard behavior and power-loss recovery remain untested.

### Production recording enabled (2026-11-12)

The user subsequently authorized graph recording on the same ECU. The
authenticated settings request completed without a restart. Today's graph
allocated 38,880 bytes of RAM, used 60-second buckets and collected four
complete points for each of the three DS3s and the aggregate. Populated
aggregate points matched the inverter sums. The 45-second polling interval
normally produces graph samples about 90 seconds apart because recording
requires at least 60 seconds between samples.

With recording enabled, a 307-second observation passed 120 Modbus reads
over one persistent TCP connection, alternating FC03 and FC04. Each inverter
supplied eight distinct successful readings; maximum response gaps were
47 / 49 / 51 seconds. Modbus power and energy matched bracketing HTTP
telemetry, and energy counters remained monotonic. No restart occurred.
Minimum free heap was 106,364 bytes. Existing exported settings and finalized
energy history were unchanged. Recording remains enabled without an error
or pending operation.

This establishes initial collection alongside production DS3 polling and
Modbus reporting during the observation. Overnight graph persistence,
power-loss recovery and downstream dashboard behavior remain untested.

## QT2 daytime reporter verification (2026-10-27)

[TobiasTTM's report](https://github.com/leaberry/ESP32C6-APsystems-ECU/pull/7#issuecomment-6454377987)
confirms a full day of operation with three QT2 inverters on his ESP32-C5 build
of dev4 (`c575acf`). The retained 36-minute capture has 472 valid replies,
including 238 from the previously rejected `0x29` unit. All frames replay
through the production decoder and energy accounting with AddressSanitizer
and UndefinedBehaviorSanitizer. Low-light inverter restarts produce no false
power spikes. See [QT2.md](QT2.md#october-27-daytime-verification) for the scope.

v1.4.20 keeps the tested QT2 logic and replaces the development version and
web asset cache versions with release versions. GitHub Actions builds both
release layouts and runs all 27 Python and eight JavaScript suites. The field
report does not establish native C6 radio behavior with QT2 or independently
calibrated grid-export energy.

## QT2 telemetry variant validation (2026-10-26)

TobiasTTM's capture contains 167 valid 105-byte replies with `0x29` at byte 11.
The decoder and fleet collector required `0x30`, rejecting every reply from
that inverter. The captured-frame regression reproduces the decoder rejection
before the fix. `ESP32C6-ECU_v1_4_19-qt2-dev4` accepts both observed variants
through shared validation while preserving the other frame checks.

Sanitized decoder, fleet collection and capture-storage tests pass. New
coverage replays three anonymized `0x29` captures, checks energy accumulation,
and passes a real reply through fleet polling. Malformed packets, configuration
replies and all other byte-11 values remain rejected without changing decoder
state. Existing `0x30` and other inverter regressions pass.

Both Arduino core 3.3.8 builds pass: 1,646,418 bytes of program storage and
110,144 bytes of static globals, leaving 217,536 bytes before runtime
allocations. The generated partition tables match the 8 MB OTA and 4 MB
USB-only layouts, and both application images fit. No hardware was flashed.

The supplied capture uses the older v1.4.13 QT2 build. Hardware confirmation
on this revision remains pending; the remaining merge check is a daytime
capture including the previously rejected inverter. Meter comparisons are
optional follow-ups. See [QT2.md](QT2.md#october-26-rejected-telemetry-variant).

## QT2 DC calibration fixtures (2026-10-25)

TobiasTTM supplied a mains-disconnected DC injection test with raw radio
captures. All 334 complete, validated replies report zero frequency. PV4
voltage supports the existing 26.3 divisor; five PV2 current levels support
86.5 counts/A. A 182-reply steady interval supports 32,000 counter units/Wh
against supplied DC power, and confirms the inverter clock runs in seconds.
See [QT2.md](QT2.md#october-25-dc-calibration-capture) for measurements and limits.

`ESP32C6-ECU_v1_4_19-qt2-dev3` applies the current and counter scales. Eleven
anonymized lab frames now exercise the production decoder, including rising
counters with zero credited production while mains is absent. Sanitized QT2
decoder, capture-storage and fleet-polling suites pass, as does the QT2 UI suite.

Both Arduino core 3.3.8 builds pass: 1,646,394 bytes of program storage and
110,144 bytes of static globals, leaving 217,536 bytes before runtime
allocations. Generated partition tables match the 8 MB OTA and 4 MB USB-only
layouts, and application images fit their slots. No device was flashed.
Other DC channels/units, actual exported AC energy and operation of this
revision on QT2 hardware remain unverified.

## QT2 timeout capture retention (2026-10-25)

TobiasTTM's follow-up exported 512 timeout records from the older
`ESP32C6-ECU_v1_4_13-qt2-dev` build, covering about 30 minutes across four
inverters. The file contains no received ASDUs. It demonstrates an export
from that installation, but cannot validate telemetry scales or the rebased
firmware. The report also identifies a panic reset and stored crash dump;
the dump and matching ELF are needed to investigate. See [QT2.md](QT2.md).

`ESP32C6-ECU_v1_4_19-qt2-dev2` records the first timeout per silent run and
counts repeated timeouts without writing more records. Sanitized production
capture tests reproduce 512 timeouts across four inverters, then 5,000 more,
while preserving preceding received frames on both ring sizes. Recovery,
changed serials, queue overflow, failed writes and low-space retry are covered.
The decoder and fleet polling regressions also pass; numerical scales and
radio behavior are unchanged.

Both Arduino core 3.3.8 builds pass: 1,646,354 bytes of program storage and
110,144 bytes of static globals, leaving 217,536 bytes before runtime
allocations. Both partition tables match the supported layouts. Physical
testing of this capture-retention change remains pending.

## QT2 rebase and voltage review (2026-10-25)

`ESP32C6-ECU_v1_4_19-qt2-dev` builds on `main` at `17d8a79` with Arduino
core 3.3.8 for both 8 MB OTA and 4 MB USB-only layouts. Each build uses
1,645,808 bytes of program storage and 110,024 bytes of static globals,
leaving 217,656 bytes before runtime allocations. Both generated partition
tables match their source layouts, and both application images fit their slots.

All 27 Python and eight JavaScript suites listed in CI pass locally. The QT2
decoder and capture-storage tests use AddressSanitizer and UndefinedBehaviorSanitizer.
New integration coverage exercises QT2 through the fleet collector, including
rejected-frame and timeout capture, four-input Home Assistant discovery,
command refusal after model changes, settings backup/restore, and SunSpec
not-implemented voltage registers. Existing DS3/YC600/QS1, pairing, control,
settings, logging and UI regressions pass.

TobiasTTM's October 25 measurements support the DC voltage scale and suggest
that the AC fields contain line-to-line voltage divided by sqrt(3). Their
reference and phase order remain unverified, so the old L1/L2/L3 labels are
removed without changing numerical scales. See [QT2.md](QT2.md) for the
measurements, interpretation and capture procedure.

This firmware still needs physical QT2 testing. Current/energy calibration,
input and phase mapping, actual SPIFFS power-loss behavior and capture downloads
on hardware remain unverified. No device was flashed during this work.

## Issue #30 follow-up: DS3 readback metadata (2026-10-14)

The reporter says the plain `DS3_pergola` still applies power limits without
displaying them. Earlier logs identify firmware 3.009 for that unit; the other
DS3s use 5.x firmware. No new packet capture was supplied, so this does not prove
which reply the reporter's unit currently returns.

A separate decoder defect was reproduced using the complete, checksummed DS3
page-B capture from [OpenAPS](https://github.com/bolkedebruin/openaps/blob/e70a8c77a30f5a166fe79c2dd1aa09ce22810516/codec/protection_read_test.go).
It starts `FBFB 5C DD DE 01 00` and carries a 500 W/input cap. The v1.4.18 decoder
requires `FBFB 5C DD DE 01 04`, so it rejects the valid reply on every retry.
The earlier fix addressed missing confirmations; its synthetic replies only used
`01 04`, and production hardware validation used 5.x units. Repeating a query
does not recover from rejecting the returned format.

The decoder now selects the DS3 command/page, checks the full declared frame
length, hex encoding, trailer and additive checksum, and then reads the cap
without requiring fixed metadata bytes. Target/calibration comparison and the
three read-only attempts are preserved. YC600/QS1 parsing is unchanged.

The fixture is the exact OpenAPS capture, not a packet from this reporter.
The new regression fails on v1.4.18 and passes with the fix through the actual
write and decoder together. Tests cover both metadata variants, the original
capture, calibration, ACK ordering, retry recovery, bad checksums/lengths,
truncation, wrong pages, malformed hex, and embedded `FEFE` data. Existing
power-control addressing, form, UI, HA-state and settings-restore checks pass.
This follow-up has not been deployed or tested on the reporter's inverter.

## Issue #30: power-limit confirmation and display (2026-10-09)

The production ECU reproduced the reported failure on a plaintext DS3 running
firmware 5.456. A temporary 20 W/input command confirmed correctly. Restoring
500 W/input returned only an intermediate control acknowledgment to the command
reader, which declared failure and saved/displayed an unknown target. A later
directed read-only query returned the original `0x2067` (500 W/input), confirming
that restoration had applied. The web page hid this failure by substituting
500 W for unknown, while Home Assistant correctly published an unknown value.

The fix makes at most three read-only confirmation queries after the existing
single write/activation sequence. Success still requires a model-specific
readback matching the calibrated target; acknowledgments, silence, malformed
replies and persistent mismatches do not imply success. The web form now leaves
an unknown target blank with an **Unknown** placeholder instead of inventing a
500 W reading. Existing HA RAM-only and Web/legacy flash-persistence behavior
is preserved.

The new host replay runs the actual write and decoder together. It fails on
unmodified main and passes with the fix for YC600, QS1 and DS3, including
calibration, missing/ACK-only/stale replies, exhaustion and transmission failures.
Power-control addressing, decoder, form, UI, HA state and settings-persistence
regressions also pass. HA tests check the published confirmed value and unknown
on failure.

Both supported layouts compile with pinned ESP32 core 3.3.8: 1,632,806 program
bytes and 108,288 global RAM bytes each. The 8 MB application header and both
3 MB OTA slots were verified; the 4 MB factory layout was staged separately.
The repository's default partition map is unchanged.

The user authorized production deployment and an isolated MQTT test. The 8 MB
application-only candidate was installed successfully and reports
`ESP32C6-ECU_v1_4_17`, build `Oct  9 2026 16:03:20`. Application size is
1,632,912 bytes; SHA-256 is
`577d0b4ab7a041edddd054645898517ea02502a128ef1928c87908dea51ce443`.
Three plaintext DS3s (firmware 5.456, 5.307, 5.456) passed these settled checks:

| Test | Targets, W/input (slots 0/1/2) | Measured total output, W (slots 0/1/2) |
| --- | --- | --- |
| One limited | 500 / 475 / 20 | 109.2 / 113.2 / 40.4 |
| Two limited, same PAN | 30 / 475 / 20 | 59.6 / 102.5 / 40.7 |
| All three limited | 30 / 40 / 20 | 59.5 / 79.2 / 40.8 |

Actual directed radio readbacks, web/API targets, NVS-backed settings exports
and live Home Assistant MQTT states agreed for every slot in every test. The
actual browser form and the individual details pages were checked. Commands
using the production HA discovery topic/session changed slot 2 from 20 to 30
and back to 20 W/input; both reported `applied` and passed radio readback.
MQTT used a temporary authenticated isolated broker, not a running HA frontend.
All observed hardware commands confirmed on the first query; the intermittent
retry recovery itself is established by the captured failure and host replays,
not by forcing an RF failure on the fixed production firmware.

The exact original physical readbacks (`2067` / `1EC9` / `2067`, corresponding
to 500/475/500 W/input) were restored. Original MQTT and other settings were
restored; confirmed targets remained known through the controlled restart.
Identity, slot order, learned peers, finalized history and the existing crash
dump were preserved. Current-day totals were saved before each restart;
hourly RAM charts/statistics restarted, with pre-restart snapshots archived.
After the final restart, four complete fleet rounds passed in 139 seconds,
with maximum response gaps of 45/47/46 seconds and no unexpected reset.
Modbus units 1-4, settings validation, clock and hostname checks also passed.
These bounded DS3 checks do not establish other-model RF behavior or a long soak.

## Issue #25: clean DS3 transport fallback (2026-09-29)

`ESP32C6-ECU_v1_4_17-rc1` prepares the production fix from main. It preserves
strict FF0E response parsing, network discovery/assignment, AES-first power
verification and the verified plaintext fallback with durable per-inverter mode.
The BB fallback applies only to DS3-family models; other models keep their
existing pairing flow. Optional detailed traces are separate from functional
receive state and use the existing recorder switch, download and clear workflow.

All 24 Python/C++ suites and seven JavaScript suites passed, with affected checks
repeated after final changes. Coverage includes captured packets, two independent
reply windows, assignment transitions, conflicts, stale/foreign/invalid replies,
radio/storage/restoration failures, existing plaintext pairing, startup migration,
backup/restore, no telemetry or peer learning during pairing, correct ACK shapes,
and authenticated trace access. Recording off, full trace storage, an active
reader and failed download-response allocation do not prevent valid pairing.
Host crypto uses a reversible AES primitive double; RF interoperability is not
established by these tests.

Both local layouts compile with pinned ESP32 core 3.3.8: **1,632,772 program
bytes and 108,288 global RAM bytes** each. The 4 MB build was staged separately;
the default 8 MB partition data is unchanged. The functional pairing session
uses 332 bytes and the optional capture uses 8,592 bytes on the host. Global RAM
is 66,880 bytes lower than experimental pair6. Firmware version strings and the
application/partition layouts were checked. Binaries and device logs are kept
outside the repository.

[The pair6 field report](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/25#issuecomment-5886929541)
confirmed normal plaintext pairing and nine successful DS3-H polling rounds,
five before and four after an ECU restart. All six fleet members completed each
round; one existing YC600 needed a retry after startup. The attached crash dump
was identical to the historical dump. The reporter also reported working power
limiting. This evidence is for the experimental predecessor, not hardware
validation of the cleaned build.

The successful pairing found the inverter already on the operating network.
Fresh assignment on an untouched inverter, successful AES communication and
inverter power-loss persistence remain unverified. The cleaned candidate needs
one reporter pairing/polling/restart check before release. See [pairing and log
collection](PAIRING.md).

The cleaned 8 MB application was subsequently tested on a production ECU with
three plaintext DS3s (firmware 5.456, 5.307 and 5.456). All three completed eight
fleet rounds over 303 seconds, with a maximum response gap of 46 seconds at the
configured 45-second interval. The 9,735 Wh daily checkpoint restored exactly;
identity, pairing, settings and finalized history were preserved. Web navigation,
settings export/validation, NTP and Modbus units 1–4 passed. No unexpected reset
or new crash dump occurred. The recorder remained disabled; the pairing trace
download worked with no recorded stages. No pairing or power-limit action was
performed. This checks normal plaintext DS3 operation, not DS3-H fallback pairing.

## Issue #24: YC600/QS1 checksum regression (2026-09-22)

The reporter's `poll-fix2` logs show four rounds accepting both DS3s and no
YC600s, with 73 checksum rejections. All three YC600s successfully paired.
The crash dump is byte-identical to the previous submission, not new crash
evidence. The new universal additive-checksum requirement was incorrect:
existing YC600 and QS1 samples in `test.ino` have zero trailer bytes despite
nonzero sums. The previous synthetic tests reproduced that same assumption.

`ESP32C6-ECU_v1_4_16-poll-fix3` applies the verified additive checksum only
to DS3 replies. YC600/QS1 retain identity, PAN, endpoint, opcode, envelope,
freshness and required-value validation. No undocumented checksum rule is
imposed on their trailer. Recorder diagnostics and the clear-logs action remain.

Host tests replay the unchanged historical YC600/QS1 payloads through the
production collector and decoder, check decoded frequency, and use their
payloads for mixed-model round tests. These tests failed before the fix and
pass afterward. Malformed legacy messages and corrupt/zero DS3 checksums
remain rejected. Polling reassembly, radio diagnostics, recorder storage and
clearing, event-log bounds and power-control radio regression tests also pass.

Both 8 MB OTA and 4 MB USB layouts passed local builds with ESP32 core
3.3.8 (1,618,438 bytes of compiled program and 105,872 bytes of global RAM).

The reporter subsequently confirmed [several hours without problems](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/24#issuecomment-5799050245)
and [successful YC600 testing the following day](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/24#issuecomment-5816870007).
This supplies field confirmation for `poll-fix3` on the affected installation.
The production DS3 observations below apply to the earlier integrated build;
QS1 coverage remains captured-message host testing, not native-radio hardware.

Final review against main retained the opt-in, bounded recorder and its
administrator-only clear action. All Python/C++ and JavaScript checks listed
in CI were rerun successfully. Both firmware layouts passed GitHub builds for
commit `127a9d2`; subsequent review changes only update verification documents.

## Integrated recorder and clear-logs action (2026-09-21)

The issue #24 diagnostic branch is merged with the polling and journal fixes.
The v2 poll log distinguishes seen identities from accepted telemetry, records
PAN-group and round masks, and counts stale, duplicate and invalid replies by
reason. It uses the existing persisted flight-recorder switch, off by default.
Disabled recording creates no new detailed poll records, counter updates or
periodic recorder writes; old logs remain downloadable after restart.

**Diagnostic snapshot > Clear recorded logs** removes the health log, both
poll-log versions and pending poll records. It preserves the enabled setting,
configuration, pairing history, production history and crash partition. Files
stay absent while disabled and are recreated lazily when enabled recording
continues. Health writes, setting changes, downloads and clearing use a
recursive storage mutex; the poll companion retains its own storage lock.
The action requires administrator authentication, allowed remote access and a
POST with the diagnostics action header. Failures are reported to the user.

Host tests cover the integrated collector, radio counters, storage bounds,
disabled operation, reboot downloads, deletion failures, active-attempt
cancellation, clearing both formats, preserved unrelated files, automatic
recording resumption, storage retry pacing and the button's error handling.
Both ESP32 core 3.3.8 layouts passed local builds. With user authorization,
combined commit `3afd51e` was deployed through matching-layout 8 MB OTA. The
1,352 Wh checkpoint (444 / 454 / 454 Wh) restored exactly. All three production
DS3s passed eight complete rounds in a 305-second observation, covering both
the shared-PAN pair and the separate-PAN inverter. The interval remained 45
seconds; maximum observed response gaps were 46 / 48 / 46 seconds.
There were no missed cycles or unexpected resets. Final output was
474.9 / 486.7 / 482.5 W, with daily totals 484 / 495 / 495 Wh. Free heap ended
at 152,380 bytes.

Every exported setting, ECU identity, inverter order and learned peer was
preserved. Finalized history (1,968 bytes) and the existing crash dump matched
the backups byte-for-byte. Web UI, settings validation, NTP/hostname and
SunSpec Modbus checks passed. The v2 log endpoint and clear button are available;
recording stayed disabled and the poll log remained empty. Production logs
were not cleared. Enabled recording and deletion are host-tested, not exercised
on production hardware. No pairing or power-limit command was sent. Previous
firmware and backups are retained for rollback. YC600 verification still needs
the reporter's hardware.

## Issue #24: polling replies and journal corruption (2026-09-21)

Built from main at `def929e`. The reporter's diagnostics showed YC600 replies
arriving during other inverters' poll transactions. Fleet polling now collects
validated telemetry from every configured responder on the current PAN, accepts
one sample per inverter per round, and skips already successful targets. A late
recovery counts toward the final round result; missing inverters remain failed.
Single-inverter manual polls and control-response matching stay isolated.

Telemetry acceptance checks the serial, PAN, cluster/endpoints, model reply
opcode, envelope length, DS3 checksum and required fields (see the correction
above for YC600/QS1). Receive timestamps
survive raw queues and fragment reassembly, preventing pre-round queued data
or partial responses from counting as fresh telemetry. Reassembly has room for
all nine supported inverters. Existing energy accounting and MQTT payloads are
preserved.

The crash dump's overwritten pointer matched the bytes from a long throttle
message written into the final journal slot. Journal messages now have bounded
copies and room for 63 characters. Rendering uses an escaped, dynamically sized
string instead of fixed row/page buffers.

Host regression tests exercise the production collector, energy decoder,
round handling, fragment parser, journal writer and renderer. Coverage includes
out-of-order and duplicate replies, malformed/control frames, stale fragments,
different PANs, late recovery, transmit failures, all nine simultaneous fragment
sessions, and the exact last-slot message that corrupted memory. Existing
power-control addressing and reply tests also pass. Both pinned ESP32 core
3.3.8 firmware layouts are built locally.

With user authorization, the 8 MB application from commit `e8b8c4e` was
subsequently installed on the production ECU using same-layout OTA. The saved
707 Wh daily checkpoint restored exactly. All three DS3s resumed polling at the
unchanged 45-second interval, including two sharing a PAN and one on another
PAN. A 301-second observation recorded seven successful complete fleet rounds,
with no missed inverter cycles or unexpected reset. Maximum observed response
gaps were 49 / 51 / 45 seconds. Final power was 354.1 / 363.7 / 361.3 W, and
current-day totals increased to 273 / 279 / 279 Wh. Free heap finished at
160,324 bytes.

ECU identity, inverter order, learned peers and every exported setting were
preserved. The 1,968-byte finalized history and previous crash dump were
byte-for-byte unchanged. Settings validation, Web UI and SunSpec Modbus reads
passed. No pairing or power-limit command was sent. The previous firmware and
pre-update backups were retained for rollback; hourly RAM statistics restart
with reboot as documented.

This verifies the DS3 polling regression on production hardware. YC600 radio
reliability still needs confirmation on the reporter's installation.

## Power-limit confirmation follow-up (2026-09-19)

The decoder now skips intermediate control acknowledgments and waits for the
model-specific limit readback, with bounded time and frame counts. It rejects
malformed hexadecimal fields, missing frame terminators and mismatched limits.
The command sequence clears old queued replies before transmission; standalone
queries also clear old replies and stop on transmit failure. Confirmed Web UI
and Domoticz limits then use the existing verified NVS persistence helper;
Home Assistant remains RAM-only. Poll timing and energy-derived power averaging
are unchanged.

Host tests replay the actual `06DE02...` acknowledgment followed by DS3 limit
readbacks for both 20 W and restoration to 500 W. They also cover ACK-only
streams, malformed/truncated replies and real limit mismatches. Radio addressing,
Web UI form, MQTT commands and persistence/interrupted-restore tests pass.
Both ESP32 core 3.3.8 builds (4 MB and 8 MB) passed. The 8 MB application was
deployed with user authorization, preserving settings, pairing, history and
the 720 Wh pre-reboot checkpoint. On production DS3 hardware, Web UI set/revert
commands both logged success. The 20 W/input request was confirmed in actual
radio readback, RAM and settings export; output settled at 42 W while the
controls remained at 441.1/438.1 W with unchanged physical limits. Restoration
to 500 W/input was confirmed in all three places; output recovered to 432.8 W
while the controls produced 445.3/441.7 W. All exported settings were
unchanged apart from replacing the target's unknown saved limit with its
confirmed normal maximum. MQTT remained disabled; its control paths were
host-tested. Persistence was checked through NVS-backed settings export and
host startup/restore tests, not a further production power cycle.


## Directed power-limit commands (2026-09-19, local validation)

Issue #18 reported that limiting one DS3 also limited another on the same PAN.
The native transport used broadcast MAC, NWK and APS delivery even when the
legacy command named one inverter. Power writes and their readback queries now
use the selected inverter's learned PAN/source, unicast delivery and MAC ACKs.
Missing, invalid or ambiguous peers fail without transmitting. Encryption and
transmission failures are returned to the shared power-control caller.
Web UI, Domoticz and Home Assistant all use that caller.

`tools/test_power_limit_radio.py` runs the actual command builder, ZNP parser and
raw frame builder with captured transmissions. It checks YC600/QS1/DS3 commands,
three peers on one PAN, all three frames in the write/readback sequence, learned
addresses, rejected peers, encryption and transmission failures, and unchanged
polling/pairing broadcasts. Radio regression, reply-decoder and pairing-parser
host tests pass, as do the Web UI form, HA/Domoticz command, pairing-path and
settings-backup suites. Both pinned-core 3.3.8 firmware layouts are built locally.

The local 8 MB build was subsequently deployed with user authorization on
2026-09-19. A Web UI test set one plaintext DS3 to 20 W/input: output settled
at 42.7 W total while the two controls produced 244.4 W and 239.4 W. Direct
radio queries confirmed only the target changed; the same-PAN control kept
its original 500 W/input limit and the separate-PAN control kept 475 W/input.
The target was restored to its original 500 W/input, verified by radio readback.
Both form submissions returned HTTP 200 and navigated back to inverter details.

The first test also exposed a confirmation bug: the power-limit decoder
consumed the intermediate `06DE02...` reply as a DS3 readback and reported zero,
so the caller marked the operation failed and saved an unknown limit (-1),
even though the inverter applied the requested setting. A later directed query
returned the correct setting. The confirmation follow-up above subsequently
fixed and verified confirmation/persistence for this sequence. YC600/QS1 and
live MQTT control were not exercised on hardware. The v1.4.15 low-output test had not established
isolation.

## Power-limit persistence follow-up (2026-09-18, local validation)

The production Web UI test after PR #19 confirmed both a 100 W/input DS3
command and its 500 W/input normal-maximum revert. Both returned HTTP 200,
redirected to inverter details, and received inverter success acknowledgements.
Low morning output did not permit a physical clipping test. During that test,
settings export continued reporting an unknown limit: live commands wrote to
`my-data`, but startup and settings backup/restore read `my_data`.

All four paths now share `POWER_LIMIT_NAMESPACE` (`my_data`). The live-command
writer uses its own Preferences handle, checks the write size and readback,
and logs `limit save failed` on failure instead of claiming a successful save.
Radio command success and flash persistence remain separate results. Home
Assistant commands remain RAM-only.

Old `my-data` values are intentionally not imported: they contain slot numbers
without serial identity and may be stale after inverter changes or a settings
restore. After installing the fix, explicitly save each desired persistent
limit again in **Inverter details > Output limit > Save limit**, then download
a new settings backup. Existing `my_data` values remain authoritative. Startup
loads the remembered value; this change does not add automatic radio commands
at boot or change the inverter's own persistence behavior.

Host tests execute the production queued action, save helper, startup load
block and backup/restore implementation. They cover every inverter slot,
Web UI/legacy MQTT value boundaries, unknown limits, failure to open/write/read
back NVS, and all 30 interrupted-restore mutation points. HA retained recovery
and control tests and the inverter reply-decoding tests also pass. No new
production firmware installation or power-loss persistence test was performed
for this follow-up. Both 4 MB USB-only and 8 MB dual-OTA builds passed
with ESP32 core 3.3.8; generated flash headers, partition layouts and image fit
were checked.

## Issue #18 power limits and Web UI redirects (2026-09-18)

[Issue #18](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/18)
reports that a DS3 accepted a 100 W per-input limit (about 200 W total) and
returned to normal output at 500 W, despite an invalid-link page after saving.
This is reporter evidence for that DS3 through the Web UI, not an independent
radio test or an MQTT power-limit test.

The confirmation used `/details?inv=N`; the registered page is
`/inverter-details?inv=N`. The fix also preserves an edited target during live
refresh and allows the same whole-watt targets as Home Assistant.

The wider redirect audit checks server redirects, JavaScript navigation, meta
refresh destinations, saved return paths and same-method route ordering against
both application and captive-portal routes. Telemetry no longer overwrites the
return path; inverter selection retains its required query parameter; the old
journal template uses lowercase `/menu`. Saved return paths are restricted to
pages with valid inverter indices, falling back to the dashboard for obsolete,
incomplete or action URLs.

Legacy/Domoticz MQTT now respects the payload length, rejects non-integer
throttle fields and rejects the index equal to the inverter count. Its topic,
JSON command shape, 20–700 W range and existing persistence path are preserved.
Home Assistant retains its separate namespace, 20–500 W range and RAM-only
limits; queued commands now recheck MQTT connection/session and night mode
before execution, as well as the existing identity and telemetry checks.

Both 8 MB dual-OTA and 4 MB USB-only firmware builds pass with ESP32 core
3.3.8. The application fits the named partition in each generated image; flash
size headers and the one-/two-application partition layouts were verified.
The redirect audit checks 67 destinations against 48 application GET routes
and seven captive-portal GET/ANY routes.

Host regression coverage uses the production form/confirmation code, return-URL
validator, MQTT callbacks, HA control loop and power-limit reply decoder. Tests
cover form routing, edited-input preservation, malformed/truncated MQTT input,
index/value boundaries, reconnects, unavailable inverters and confirmed/failed
HA commands. These tests do not establish physical output, broker timing or
flash persistence on a device. No firmware was deployed during this review.

## Issue #17 reporter verification (2026-09-16, v1.4.14)

[The reporter's follow-up](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/17#issuecomment-5701304771)
confirms native Home Assistant MQTT operation in their test installation after
switching from the legacy format. Their comment spells the release `V1.14.14`;
the discussion concerns v1.4.14.

| Feature | Reported hardware result | Scope of verification |
|---|---|---|
| YC600 pairing and operation | Paired successfully and reported working well | One reporter's YC600; no detailed YC600 telemetry capture or control test supplied |
| Multiple DS3s in Home Assistant | Both DS3s appear directly as separate devices with readings | Native HA MQTT discovery and separate telemetry in this installation |
| DS3 sensor display | Screenshot shows solar power/energy, temperature, AC voltage, frequency and both panel powers for each DS3 | Display and separation confirmed; not a calibrated accuracy test or Energy dashboard statistics validation |
| HA power-limit entity | Present for both DS3s, with unknown values | Discovery of the control only; physical throttling was explicitly not tested because of cloudy weather |
| Existing Energy dashboard history migration | Planned by reporter | Preservation of their previous two years of history has not been confirmed |

The [attached screenshot](https://github.com/user-attachments/files/32299564/mqtt_issue_v1.14.14.pdf)
shows HA solar power of 16 W and 31 W alongside ECU readings of 15.6 W and
31.1 W. The per-panel readings also agree to HA's displayed rounding. This
supports correct separation of the two DS3s in native HA mode; it does not
establish a change or fix to legacy format 2.

These are attributed field results, not independent reproduction. Broker
restart/persistence recovery, simultaneous HA/Domoticz load, physical power
limits and long-term Energy statistics remain unverified by this report. The
earlier dated test records below retain their original scope.

## Issue #11 reporter verification (2026-09-13, v1.4.14)

[The reporter's test results](https://github.com/leaberry/ESP32C6-APsystems-ECU/issues/11#issuecomment-5653722474) confirm the following on their installation:

| Feature | Reported hardware result | Scope of verification |
|---|---|---|
| Custom NTP server | Verified: works | Their custom server; no claim about every server or failure mode |
| Home Assistant MQTT | Verified: works | Basic HA MQTT integration; individual sensors, Energy statistics, throttling and recovery were not described |
| Antenna switching | Verified: works | Reporter measured about +20 dB with the external antenna in their setup; advanced GPIO configurations and other boards remain unverified |
| Hostname change | Verified: works | Their network; this does not establish every DHCP/DNS/cache behavior |
| Settings backup/restore | Not tested by reporter | Explicitly excluded from their tests; same-board restore and replacement-board pairing continuity remain open |
| Energy history restore | Restore accepted, today's display empty | Consistent with the implemented behavior below; the comment does not verify restored completed-day records |

These are attributed field results, not independent reproduction. They update
the earlier dated hardware-test gaps below without extending them to features
the reporter did not describe.

### Current-day restore code review

- `energySendHistoryBackup()` sends only the finalized journal (or an empty
  file when none exists). It does not export today's RAM or the separate
  shutdown checkpoint.
- `energyRestoreUploadFinish()` validates and replaces the journal, removes
  the current-day checkpoint, then calls `energyHistoryBegin()`. That function
  resets today's totals, fractional energy, hourly buckets and daily statistics
  before loading the restored journal. A same-board saved checkpoint therefore
  cannot recover today after an explicit history restore.
- A zero-record backup passes the record-size and CRC validation loops. Restore
  can legitimately report success with no finished days and an empty today.
- The web success notice already says current-day RAM counters were reset.
  Success means the uploaded journal was accepted, not that today's data was
  present. This matches the reporter's symptom; it does not by itself prove
  anything about the contents of their backup.
- Settings restore is separate: it leaves history/checkpoint files alone but
  restarts the ECU. The settings JSON does not contain today's data. Normal
  reboot checkpoint recovery is different from importing a history backup.

No production restore was performed during this review. See the README's
[restore instructions](README.md#restore-production-history) for the user-facing
consequences and the earlier native-journal hardware verification below.

## Broker connection test and ECU_ID warning (2026-09-12)

The 4 MB and 8 MB builds compile locally. Host tests exercise the real connection
handlers and worker with success, broker refusals, authentication failures,
unreachable-broker results, request validation, overlapping tests, stale results
and worker-allocation failure. They verify a separate temporary client, saved
password fallback, typed credentials, disconnect cleanup and no settings writes.
UI tests cover success, refusal, busy responses, network errors and timeouts.
The connection test does not publish or subscribe, so it cannot establish topic
permissions. These additions have not been deployed to production hardware.

## Local menu, MQTT and OTA changes (2026-09-12)

Based on merged main. The 4 MB USB-only and 8 MB OTA layouts compile locally
with ESP32 core 3.3.8. All Python host regressions and JavaScript UI checks pass.
The new handler tests cover independent MQTT modes, preserved disabled settings,
validation and save failures, OTA checkpoint failure before any firmware write,
explicit checkpoint opt-out, zero production, authentication, unavailable OTA,
write failures, incomplete uploads and concurrent uploads. CI includes these tests.
Desktop and phone-width browser renders show the reordered menu, combined MQTT
form and OTA checkbox without horizontal overflow.

This change has not been flashed to hardware. Host tests do not establish
power-loss durability or live inverter operation during an OTA upload. The OTA
checkpoint saves daily totals only; hourly charts and production after the
checkpoint remain RAM-only. No periodic flash writes were introduced.

## Local CI fix and documentation review (2026-09-12)

PR12 run [34702769670](https://github.com/leaberry/ESP32C6-APsystems-ECU/actions/runs/34702769670)
and PR13 run [34705072334](https://github.com/leaberry/ESP32C6-APsystems-ECU/actions/runs/34705072334)
both stop in `tools/test_wifi_hostname.py`, before the firmware build. The host
C++ harness uses `uint32_t` but did not include `<cstdint>`. The resulting
`PORTAL_REBOOT_DELAY_MS` error is a consequence of the missing type. The local
GCC 11 standard-library headers had supplied the type indirectly; the GitHub
runner did not. The harness now includes its dependency explicitly. Matrix
fail-fast also cancels the other build after a failing job; cancellation is not
a separate firmware compiler error.

All Python host regressions and the three JavaScript UI checks pass locally.
Firmware source and partition maps are unchanged, so the previous two-variant
build evidence still applies; no new firmware build or board flashing was done
for this edit. At the initial review, these changes were local only. The header
fix was subsequently backported to PR12, and PR13 and the documentation PR
were rebased onto it for GitHub validation. PR12 then passed both firmware
builds and merged. PR13 exposed the same missing `<cstdint>` dependency in
`tools/test_power_limit.py` (`uint8_t`); that harness now also includes the
header explicitly.

README installation/upgrade filenames were checked against release packaging.
Application-only USB addresses and sector-aligned image spans were checked
against both partition CSVs and the built images. The partition comparison
reads 3,072 bytes, matching the generated partition binaries. Local Markdown
links were checked. These are static/documentation checks, not a physical USB
upgrade or power-loss test.

## Home Assistant MQTT (2026-09-12)

Both 4 MB and 8 MB variants compile with ESP32 core 3.3.8 and ArduinoJson
7.4.2. Each application uses 1,595,784 bytes; static globals use 93,424 bytes.
The HA client additionally allocates an 8 KB MQTT buffer when configured,
plus transient JSON documents. No board was flashed.

`tools/test_home_assistant.py` compiles the actual HA MQTT modules against an
in-memory retained broker, with no filesystem or NVS API available. It passes
initialization, acknowledged counters, lost-echo reconnect, reboot recovery
with pending deltas, failed publication, removed-inverter totals, invalid data,
energy availability, Energy discovery metadata, stable serial identity,
component tombstones, discovery inventory acknowledgment and disable cleanup.
It also tests stale/unavailable commands and successful/failed controls.

`tools/test_power_limit.py` tests the actual query decoder for YC600/QS1/DS3,
calibrated limits, mismatches, truncated data and missing replies. New CI steps
run both tests. Existing Python host and JavaScript UI regressions pass.
The legacy MQTT implementation, format builders and command handler have no diff.

Counter/discovery durability depends on retained broker persistence. An MQTT
echo does not guarantee a broker disk flush. Broker persistence/restart behavior,
detailed Home Assistant discovery and Energy statistics, real inverter throttling,
replacement-board counter continuity and simultaneous MQTT client load remain
integration/hardware checks. HA limit commands are RAM-only; only explicit HA
configuration saves write the existing settings file. Existing history writes
are unchanged.

## Settings backup and restore (2026-09-12)

Both 4 MB and 8 MB variants compile with Arduino core 3.3.8. Each application
uses 1,560,468 bytes; static globals use 90,128 bytes. No board was flashed.

`tools/test_settings_backup.py` compiles the actual export, validation, upload,
restore and radio-identity functions with ArduinoJson and fake filesystem/NVS
stores. It passes round trips, malformed records, CRC/schema/value rejection,
incomplete exports, original/restored radio addresses, orphan-peer preservation,
inverter replacement, saved power limits, insufficient staging space,
authentication, incomplete/oversized uploads, preview without writes and all
four optional network/antenna restore combinations. Failure injection at each
of 30 apply mutations retains the manifest, blocks startup and completes on
retry. Production-history and current-day checkpoint sentinel files remain
unchanged in every restore scenario.

`tools/test_settings_ui.js` passes preview/confirmation, all restore selections,
error handling, the file-size limit and stale-file-selection tests. The page was
visually checked at 390 px width in Edge with the firmware stylesheet: no
horizontal overflow; network/antenna options are unchecked and Restore is
disabled before validation. Both new tests run in CI.

Existing ECU identity, hostname, NTP/antenna, pairing-path/storage, pairing
audit, ZNP parsing and pairing-status regressions also pass. Same-board restore,
replacement-board pairing continuity, real flash power-loss recovery and Wi-Fi
reconnection remain hardware checks.

## Wi-Fi hostname fixes (2026-09-12)

Both 4 MB and 8 MB variants compile with Arduino core 3.3.8, each using
1,522,212 bytes of application storage and 90,128 bytes of static globals.
`tools/test_wifi_hostname.py` compiles the actual hostname functions and both
HTTP save handlers with Wi-Fi/NVS stubs. It verifies startup ordering, active
versus global hostname reporting, startup failures, normalization and the
31-character boundary, NVS open/write/readback failures, and success/reboot
behavior for both setup and Network forms. The test also runs in CI.

No board was flashed during that initial review. The Issue #11 report above
now confirms the hostname change on the reporter's network. DHCP packet details
and other routers' lease/DNS/cache behavior remain unverified. No mDNS service
was added.

## Guarded ECU identity generation (2026-09-12)

The 4 MB and 8 MB builds with identity initialization each use 1,520,126 bytes
of application storage and 90,128 bytes of static globals. Both compile with
Arduino core 3.3.8. `tools/test_ecu_identity.py` compiles the actual identity
and configuration serialization code against ArduinoJson with fake flash/NVS.
It passes generation/reboot reuse, custom-ID preservation, paired/gapped/orphan
record guards, invalid storage, unknown configuration-field preservation,
failed writes/renames, and interrupted-save recovery. The existing pairing-path
and seven pairing-storage scenarios also pass. No board was flashed; physical
pairing with a newly generated identity still needs a hardware check.

## NTP and antenna configuration (2026-09-12)

Both 4 MB USB-only and 8 MB OTA variants compile with Arduino core 3.3.8.
Each application uses 1,516,078 bytes; static globals use 90,128 bytes, leaving
237,552 bytes before runtime allocations. Decoded generated partition tables
confirm the 4 MB factory layout and the 8 MB dual-OTA layout.

`tools/test_device_settings.py` passes against the actual validation, antenna
startup and NTP functions with hardware stubs: default unmanaged operation,
invalid-settings fallback, XIAO levels, reversed polarity, no enable pin,
reserved/duplicate GPIO rejection, server validation, failed cold-boot sync,
retry throttling, server changes and preservation of the clock during outages.
`tools/test_antenna_ui.js` passes all 12 mode/board/enable combinations. The
existing timezone suite also passes, including autonomous DST transitions,
energy rollovers and concurrent clock reads/settings changes.

The antenna template was rendered in a 390-pixel-wide headless Edge viewport
with the firmware stylesheet. Unmanaged, XIAO and Advanced states were visually
checked; the form has no horizontal overflow and remains valid with the enable
pin disabled. XIAO wiring and its photo link were checked against Seeed's docs.
At that initial review, physical antenna switching, reception quality and a
real private NTP server had not been tested. The Issue #11 report above now
confirms those functions on the reporter's setup. Advanced GPIO/polarity choices
and other boards remain unverified. No device was flashed during this review.
This document records evidence for the current source tree. It is not a claim
that every supported inverter model or control path has been field-tested.

## Reproducible build environment

Verified on 2026-08-15 with:

- Arduino CLI and Espressif Arduino core 3.3.8;
- target `esp32:esp32:esp32c6`;
- Zigbee mode `default` (ZBOSS disabled);
- the included 8 MB dual-OTA layout and 4 MB USB-only alternative;
- ArduinoJson 7.4.2, PubSubClient 2.8, NTPClient 3.2.1, Time 1.6.1 and
  PSACrypto 1.1.1; and
- ESP Async WebServer 3.12.0 and AsyncTCP 3.5.0.

Final v1.4.10 sizes for both layouts:

```text
8 MB application: 1,487,638 bytes
4 MB application: 1,487,638 bytes
Global variables: 89,008 bytes (238,672 bytes free)
8 MB OTA application slot: 3,145,728 bytes
8 MB OTA application-slot margin: 1,658,090 bytes
4 MB factory application slot: 3,538,944 bytes
4 MB application-slot margin: 2,051,306 bytes
```

GitHub Actions explicitly copies `partitions-8mb-ota.csv` or
`partitions-4mb-noota.csv` before compiling, so changing the repository default
to 8 MB does not make the 4 MB artifact ambiguous. Both variants were also
compiled in a clean Ubuntu environment after applying the documented
`sunMoon`/Time 1.6.1 header compatibility adjustment used by the workflow.

## Live hardware evidence

Testing used an 8 MB ESP32-C6 with Wi-Fi active and three plaintext DS3
inverters in range. It verified:

- raw channel-16 receive while serving the web UI;
- proprietary APsystems pairing reply parsing;
- safe unique-peer inference when an inverter omits its pairing-ID announcement;
- persistence of PAN and short radio address across reboot;
- two inverters on one PAN plus a third on another PAN;
- transient Wi-Fi/802.15.4 coexistence retry;
- one jittered retry when contention interrupts a fragmented reply;
- APS fragment acknowledgements, 105-byte reassembly and telemetry decode;
- firmware versions `5.456`, `5.307` and `5.456` from the three units;
- repeated 45-second fleet polling with the web and Modbus services active;
- first-post-reboot energy baselining without a false power spike or duplicate
  production; and
- v1.4.x OTA installation with NVS/SPIFFS configuration preserved;
- lossless download of a 96-byte, two-record history journal with attachment
  headers;
- rejection of malformed restore input and an incorrect wipe confirmation with
  HTTP 400 while preserving the journal; and
- successful restore of that native journal with identical before/after
  SHA-256 and unchanged daily totals;
- v1.4.4 administrator-password validation rejecting an incorrect current
  password, mismatched confirmation and shared role passwords without changing
  stored credentials; and
- the read-only `user` account receiving the dashboard while being rejected
  from the administrator menu;
- retrieval of a 12,196-byte ESP-IDF flash coredump from a field watchdog
  failure and identification of the stalled `async_tcp` task; and
- 656 authenticated API requests in 45 seconds while a deliberately
  non-reading WebSocket client applied backpressure, with all three inverters
  continuing to poll and at least 151 KB of free heap remaining.

The boot-time AES known-answer test passes the published reverse-engineered
vector. Hardware validation of an encrypted inverter remains open. A deliberate
successful wipe was not performed on the field device; its confirmation guard
and non-destructive rejection path were tested instead.
