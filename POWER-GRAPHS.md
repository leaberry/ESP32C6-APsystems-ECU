# Detailed power graphs

Open **Menu > Energy history** as `admin` and select **Enable detailed history**.
The ECU starts with the next successful poll. Collection is off by default.

Choose 24 hours, 3 days, 10 days or 30 days. Point to a reading or tap it to
see the power in watts. The browser shows local times. A gap means the ECU has
no sample for that interval, which is common overnight. The fleet line needs
a reading from every configured inverter in the interval.

## What survives a restart

The ECU saves the previous day's graph at **midnight UTC**. Daily energy totals
follow **local midnight**. A restart loses graph samples since the last UTC
boundary, even if you saved today's energy total. Neither ECU backup includes
graphs or the switch that enables them.

## Upgrading with saved graphs

Leave detailed history enabled. Keep the same inverter order and radio
addresses through the upgrade. Once the clock has synced, open **Menu >
Energy history**, choose **Last 30 days** and check **All inverters** and
each individual inverter. You can see saved days immediately. The chart
covers a rolling 30 days, so the oldest day may appear only in part.

Earlier versions identified inverters by their short radio addresses.
The ECU checks the ordered list of addresses against each saved day. At
midnight UTC it converts matching files to use the current serial numbers.
The conversion preserves readings, gaps and sample counts. The usual
[age limits](#sample-intervals) still apply. If space runs low, the ECU
keeps the original file and tries again at the next nightly save.

If you see a warning about hidden graphs, check the inverter list against
your original settings. Old files cannot distinguish a replacement that
reused the same radio address. Avoid changing or re-pairing inverters
until conversion finishes. An administrator can check
`/api/graph` for `legacy_days` awaiting conversion and `hidden_days` that
do not match. Hidden days age out normally. After conversion, changing
the radio address of the same inverter leaves its graphs visible.

To reclaim the space, choose **Turn off & clear detailed history** and confirm
with **Turn off and clear**. Daily energy records, hourly totals, Modbus and
MQTT keep working. Cancel or press Escape to leave collection unchanged.

## Sample intervals

| Age in UTC days | Detail |
|---|---|
| Today and the previous three days | Latest reading per interval |
| Through day 10 | Averages over at least five minutes |
| Through day 30 | Averages weighted by sample count over at least an hour |
| Older | The ECU removes these graph samples |

The ECU rounds the poll interval up to whole minutes. For example, 45 seconds
uses one minute and 90 seconds uses two. Each fleet round uses its start time
so replies on opposite sides of a minute boundary stay together. A later
reading in the same interval replaces the earlier one. Empty intervals stay
empty. Changing the poll interval changes the graph resolution the next UTC
day. Slower polling immediately reduces the number of readings.

## Storage and diagnostics

The archive is capped at **192 KiB including its temporary replacement file**.
It also leaves a quarter of the filesystem plus 16 KiB unused before starting a
write. A low-space or write failure produces a visible warning. The ECU keeps
settings and diagnostics intact and waits for the next nightly batch to try
again. With the maximum nine inverter slots, the worst normal
archive is about 142.5 KiB (about 168 KiB during replacement), plus up to 38 KiB
of RAM for the current day. At five-minute polling the archive is about 89 KiB
and current-day RAM about 7.6 KiB. These sizes exclude filesystem overhead.

If a saved day cannot be read, keep its files for diagnosis before using
**Turn off & clear detailed history**. While signed in, save the response from
`http://<ECU-IP>/api/graph` together with **Menu > Diagnostic snapshot > Download
report**. The graph status includes the last validation failure's
filename, reason, byte count, day, interval and CRC values. It distinguishes
read/open failures from a checksum mismatch. The warning alone does not prove
flash damage. `skipped_busy` counts readings skipped while the history lock was
occupied. Missing days before collection began are not validation failures.
An administrator can download the original bytes of a suspect graph file:
for `/graph-7.bin`, use `http://<ECU-IP>/api/graph/file?slot=7`. Only slots
0 through 30 are accepted. This diagnostic download preserves the file
unchanged, including invalid data. Use the [energy backup](README.md#back-up-settings-and-production-data) for restores.
