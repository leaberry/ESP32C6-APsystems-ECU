# ESP32-C6 APsystems ECU

This project turns an ESP32-C6 board into a local controller (ECU) for up to
nine APsystems YC600, QS1, DS3 or QT2 solar microinverters. It reads production over
the board's built-in radio and shows it in a web page. No separate Zigbee module
or cloud account is needed.

Use an **8 MB ESP32-C6** board if possible. It supports updates over Wi-Fi (OTA).
A **4 MB ESP32-C6** also works, but updates require USB. Check the board's flash
size; the chip name alone does not tell you the size.

Plaintext DS3 pairing and polling have been tested on hardware. A reporter has
also confirmed YC600 pairing and operation, plus separate Home Assistant MQTT
devices and readings for two DS3s in v1.4.14. QS1, encrypted communication,
physical power limits and replacement-board pairing still need field testing.
See [LIMITATIONS.md](LIMITATIONS.md) for the scope of these results.

QT2 monitoring is experimental. TobiasTTM confirmed a full day of operation
with three QT2 inverters using his ESP32-C5 build of the dev4 source.
It adds four PV inputs, three AC readings with unverified phase mapping, and
automatic diagnostic capture. Thanks to TobiasTTM for the idea, captures and
reference measurements. Release binaries target ESP32-C6; the C5 test does not
establish C6 radio behavior with QT2. See [QT2.md](QT2.md) for the evidence and
remaining calibration limits.

## Find the instructions you need

- [Install on a new board](#install-on-a-new-board)
- [Connect Wi-Fi and set up the ECU](#connect-wi-fi-and-set-up-the-ecu)
- [Add and pair inverters](#add-and-pair-inverters)
- [Back up settings and production data](#back-up-settings-and-production-data)
- [Collect detailed power graphs](POWER-GRAPHS.md)
- [Upgrade without losing settings or data](#upgrade-without-losing-settings-or-data)
- [Restore settings or production data](#restore-settings-or-production-data)
- [Replace a failed ECU board](#replace-a-failed-ecu-board)
- [Understand ECU_ID](#understand-ecu_id)
- [Connect Home Assistant](#connect-home-assistant)
- [Build from source](DEVELOPMENT.md)

## Install on a new board

These steps are for a blank board or a deliberate fresh start. **They erase the
board's old settings, pairing and production data.** For an existing ECU, use
[the upgrade instructions](#upgrade-without-losing-settings-or-data) instead.

### 1. Download the right files

Open [GitHub Releases](https://github.com/leaberry/ESP32C6-APsystems-ECU/releases)
and choose the release you want. Download and unzip the bundle for your board:

| Board | Bundle | First-install file inside |
|---|---|---|
| 8 MB | `ESP32C6-APsystems-ECU-8mb-ota.zip` | `ESP32C6_ECU-8MB-OTA.merged.bin` |
| 4 MB | `ESP32C6-APsystems-ECU-4mb-noota.zip` | `ESP32C6_ECU-4MB-noOTA.merged.bin` |

If a change is not in a release yet, signed-in GitHub users can download the
matching artifact from a **successful** [Actions build](https://github.com/leaberry/ESP32C6-APsystems-ECU/actions).
Check `BUILD-INFO.txt` for its version and commit. Keep the bundle; it also
contains the application image needed for later updates.

### 2. Set up the USB tool

The commands below use **Windows PowerShell** and Python 3. Install Python from
[python.org](https://www.python.org/downloads/) if `py --version` does not work.
Connect the board with a USB **data** cable. Open PowerShell in the folder
where you extracted the firmware and run these commands.

```powershell
py -m pip install "esptool>=5,<6"
py -m serial.tools.list_ports
```

If several ports appear, compare the list with the board unplugged and plugged
back in. Replace `COM7` throughout with the port that reappears. Close any
serial monitor before using the port. On Linux or macOS, use `python3` instead
of `py` and your device path instead of `COM7` (for example `/dev/ttyACM0`).

Check the detected flash size:

```powershell
py -m esptool --chip esp32c6 --port COM7 flash-id
```

If it cannot connect, hold **BOOT**, press and release **RESET**, then release
**BOOT** and retry. Some boards need a manual RESET after flashing too.

### 3. Flash the new board

For an **8 MB** board:

```powershell
py -m esptool --chip esp32c6 --port COM7 erase-flash
py -m esptool --chip esp32c6 --port COM7 --baud 460800 write-flash 0x0 ESP32C6_ECU-8MB-OTA.merged.bin
```

For a **4 MB** board, use these commands instead:

```powershell
py -m esptool --chip esp32c6 --port COM7 erase-flash
py -m esptool --chip esp32c6 --port COM7 --baud 460800 write-flash 0x0 ESP32C6_ECU-4MB-noOTA.merged.bin
```

Wait for a successful write and verification, then reset the board. If transfers
fail, try `--baud 115200`. Never put the 8 MB image on a 4 MB board.

For a graphical Windows tool, use Espressif's
[Flash Download Tool](https://docs.espressif.com/projects/esp-test-tools/en/latest/esp32c6/production_stage/tools/flash_download_tool.html):
select **ESP32-C6**, **Develop**, the merged file at address `0x0`, **DoNotChgBin**,
and your COM port. This is also a first-install procedure.

## Connect Wi-Fi and set up the ECU

1. Connect your phone or computer to the ECU's open Wi-Fi network,
   named `aps-ecu-xxxxxx`.
2. Open `http://192.168.4.1/` if the setup page does not appear.
3. Type your **2.4 GHz** Wi-Fi network name (SSID) and password. Match the
   capitalization and spaces. If no suggestions appear or your network is
   hidden, you can still enter its name.
4. Choose a hostname, such as `solar-ecu`. Leave **DHCP** enabled unless you
   already know the static IP address, netmask and gateway you need.
5. Set an administrator password and save. The ECU restarts.
6. Rejoin your normal Wi-Fi. Find the ECU's IP address in your router's device
   list, then open that address in a browser, for example `http://192.168.1.50/`.
7. Sign in as `admin` with the password you chose. In **Menu > Polling and
   access**, also change the read-only `user` password. Factory defaults are
   `admin` / `0000` and `user` / `1111`. New passwords must have 8–32 printable
   characters with no spaces, and the two passwords must differ.
8. In **Menu > Time and location**, enter your latitude, longitude and time
   zone. Leave the NTP server as `pool.ntp.org`, or enter your own server's
   hostname or IPv4 address without `http://` or a port.
9. Leave automatic polling at **300 seconds** while checking your installation.
   Correct time and location let the ECU stop polling overnight.

Reserve the ECU's IP address in your router so bookmarks keep working. The ECU
requests your hostname, but the router controls its displayed name and local
DNS records. Use the IP address if the name does not work. There is no mDNS
(`.local`) service. Static IP mode does not send a DHCP hostname.

Keep the board near the inverters, away from metal, dry and out of direct sun.
Use a stable USB power supply. If Wi-Fi cannot reconnect, the ECU can return to
its setup access point.

### Choose an antenna, if needed

**Menu > Antenna** defaults to **Unmanaged**. This leaves the antenna pins
alone. On the Waveshare ESP32-C6-Zero-B, the onboard antenna works by default.

To control the switch, connect a suitable external antenna before choosing
**External**. Select **Internal** or **External**, choose your exact board,
save and restart the ECU.

| Board | Internal | External | Enable pin |
|---|---|---|---|
| Seeed Studio XIAO ESP32-C6 | GPIO14 LOW | GPIO14 HIGH | GPIO3 LOW |
| [Waveshare ESP32-C6-Zero-B](https://docs.waveshare.com/ESP32-C6-Zero-B?variant=ESP32-C6-Zero-B) | GPIO7 LOW (ceramic) | GPIO7 HIGH (IPEX 4) | None |

The Zero-B preset is specific to the **-B** model. For other boards, use
**Advanced** only if you know the chip GPIO numbers, polarity and any enable
pin from the board's schematic. Keep your previous settings backup if you
use the new preset. Firmware 1.5.0 can't import backups containing it.

## Add and pair inverters

Pair during daylight, when the inverter is powered. Place the ECU close enough
for a strong radio signal.

1. Open **Menu > Inverters > Add inverter**.
2. Enter the inverter's printed **12-digit serial number**. Use each serial once.
3. Select its model and a useful name, such as `Garage roof`.
4. Mark only the PV inputs that have panels connected. DS3 has two inputs.
5. Leave calibration at its default unless you have a verified correction.
   The Domoticz index is only needed for the legacy Domoticz MQTT format.
6. Select **Save inverter** first, then **Pair inverter**. Wait for the result.
7. Check the dashboard after two successful polls. The first sets the energy
   baseline. The next uses the change in energy to estimate power.
8. Repeat for each inverter and download a fresh settings backup.

If pairing fails, check the serial number, model, power and distance to the ECU.
Open **Menu > Diagnostic snapshot**. For a trace, follow the
[pairing guide](PAIRING.md) before trying again. Keep your existing settings
and ECU_ID while troubleshooting.

## Back up settings and production data

Before an upgrade, sign in as `admin` and download two files.

1. Under **Menu > Settings backup**, select **Download settings backup (.json)**.
   Check that the file has data. **It contains passwords in plain text.** Store
   it privately. It also contains the ECU_ID, radio identity, learned peers,
   inverter list, pairing records, saved limits and connection settings.
2. Under **Menu > Energy history**, select **Download restorable backup**.
   Keep the `.bin` with the matching settings file. It contains completed days
   saved to flash. If you also want a readable copy of today, choose
   **Download CSV**. The ECU cannot import a CSV.

If you see `Daily journal unavailable`, the ECU is holding completed days
in RAM. Leave it powered while you check storage. Wait for the missing dates
to appear in history, then download a fresh backup.

For a restart on the same board, choose **Save today to flash now** just
before shutting down. The ECU reloads that total after restart. Anything
produced after the save can be lost. The hourly chart and operating statistics
start over. A checkpoint stays on that board and doesn't enter either download.

For a replacement board, wait until the local day has finished if possible,
then download history again. Let the clock run normally. Changing it can
assign readings to the wrong day.

Keep dated copies, especially before adding, removing or pairing inverters.
Neither file includes [detailed power graphs](POWER-GRAPHS.md), grid profiles,
diagnostic logs, crash dumps or Home Assistant's retained counters.
[Back up your MQTT broker separately](HomeAssistant.md#mqtt-backups-and-counter-recovery).

## Upgrade without losing settings or data

Use these steps only when keeping the **same partition layout**. A partition
layout is the map that separates firmware from settings and history in flash.
Changing that map requires backups and a fresh installation followed by restore.

First download both backups above. Keep them if you plan to go back to an
older release. See the [history format warning](#restore-settings-or-production-data)
before downgrading. Keep the inverter list and radio addresses
unchanged during the upgrade. [Detailed power graphs](POWER-GRAPHS.md#upgrading-with-saved-graphs)
from earlier releases appear automatically when the list matches.

For USB upgrades, save today's total just before flashing. The OTA page offers
the automatic save described below.
Keep your administrator password, ECU IP address and firmware bundle handy.

### OTA: update an 8 MB board over Wi-Fi

1. Open **Menu > System information** and check **OTA available: Yes**.
2. Download `ESP32C6_ECU-8MB-OTA.bin` for the new release. This is the
   **application** file; its name does **not** contain `.merged`, `.bootloader`
   or `.partitions`.
3. Open **Menu > Firmware update** and choose the application file. Leave
   **Save today's total before updating** checked and select **Install firmware**.
   In v1.5.1 the page waits for the current radio operation to finish
   before saving the total and sending the file. Keep
   the page open. Production between the save and restart can be lost.
   If the save fails, the upload stops. Fix the reported problem and retry.
   If your version lacks the checkbox, use
   **Energy history > Save today to flash now** before starting the update.
4. Keep power and Wi-Fi connected until the page reports success. Select
   **Restart ECU** when offered.
5. Reopen the ECU and check its version, inverter list, polling and history.

OTA writes a spare firmware slot and keeps settings, pairing and history.
It cannot change the partition layout and is unavailable on 4 MB boards.

#### If v1.5.0 says "ECU busy. Retry shortly."

The installed firmware handles the upload. On v1.5.0 this message means
the ECU could not start the energy save. It hasn't started writing the image.

1. Open **Menu > Polling and access**. If **Enable automatic polling** is
   checked, clear it and select **Save settings**. This setting survives a restart.
2. Wait for the current polling round to finish. Avoid manual polls during
   the update. Leave **Save today's total before updating** checked and
   retry the application image from **Menu > Firmware update**.
3. If the same busy message persists, use **Energy history > Save today to
   flash now** and verify that it succeeds. Only then, with polling still
   off, clear the update page's save checkbox and upload immediately. This
   uses the checkpoint you just saved. If the manual save fails, keep the
   checkbox checked and resolve the save failure first.
4. Restore the original polling setting after restarting or if you stop the
   update. Check that polling resumes in daylight.

These steps apply only to that busy message. If a write fails or the
connection drops during upload, check the ECU before retrying.

### USB: update either board size while keeping its data

Do **not** run `erase-flash`, use `--erase-all`, or flash a `.merged.bin` for
this procedure. Even without a separate erase command, a merged file can write
across settings areas. The repository's `Flash-Firmware.ps1` helper writes a
merged image; `-SkipErase` does **not** make it a data-preserving upgrade tool.

Use the [USB tool setup](#2-set-up-the-usb-tool) above. Download and unzip the
new release bundle, then open PowerShell in that folder. Close serial monitors.
Replace `COM7` with your board's port.

Optionally save a complete emergency image of this board before writing:

```powershell
py -m esptool --chip esp32c6 --port COM7 read-flash 0 ALL ecu-before-upgrade.bin
```

Keep this file private; it contains settings and passwords. It is a same-board
recovery image, not the normal settings backup for a replacement board.

**Check the partition map before upgrading.** Read the 3,072-byte table:

```powershell
py -m esptool --chip esp32c6 --port COM7 read-flash 0x8000 0xC00 installed-partitions.bin
```

For **8 MB**, compare it to the new release's table:

```powershell
(Get-FileHash .\installed-partitions.bin -Algorithm SHA256).Hash
(Get-FileHash .\ESP32C6_ECU-8MB-OTA.partitions.bin -Algorithm SHA256).Hash
```

For **4 MB**, use `ESP32C6_ECU-4MB-noOTA.partitions.bin` in the second command.
The two hashes must match. If they differ, stop: use the partition-change
procedure below instead. Do not write a new partition table over existing data.

For an **8 MB** board with the matching layout, write the application to both
firmware slots. This covers whichever slot the bootloader currently selects:

```powershell
py -m esptool --chip esp32c6 --port COM7 --baud 460800 write-flash 0x10000 ESP32C6_ECU-8MB-OTA.bin 0x310000 ESP32C6_ECU-8MB-OTA.bin
```

For a **4 MB** board with the matching layout, write its single application:

```powershell
py -m esptool --chip esp32c6 --port COM7 --baud 460800 write-flash 0x10000 ESP32C6_ECU-4MB-noOTA.bin
```

These addresses come from this repository's partition files. The commands
leave settings, pairing and history areas alone. The 8 MB command replaces both
firmware copies, so it does not retain the old version as an OTA fallback.
Keep power stable and wait for successful verification. Reset, then check the
version, inverter list and production history. If an update fails, reconnect in
BOOT mode and retry the same application-only command.

On Linux use `sha256sum` for the two table files; on macOS use `shasum -a 256`.
The esptool command syntax is described in
[Espressif's reference](https://docs.espressif.com/projects/esptool/en/latest/esp32c6/esptool/basic-commands.html).

### Change layouts, or recover a board that needs a fresh installation

1. Download settings and restorable history while the old firmware still works.
2. Keep a CSV too if you need a record of the unfinished day.
3. Follow [Install on a new board](#install-on-a-new-board) with the correct
   merged image. This step erases data.
4. Set up Wi-Fi, then restore settings and history using the next section.

If you cannot reach the web interface, a complete USB read can preserve an
emergency copy before an erase. Do not assume a raw image can be moved to a
different board or layout. Ask for help before erasing the only copy of your data.

## Restore settings or production data

Restore **settings first**, then the matching history file. The settings file
restores pairing and the inverter list. History restore replaces production
records only. Keep the broker backup separate.

**Older history files need the original inverter order.** A backup made by
the published v1.4.21 release or earlier has no serial numbers. Restore the
matching settings before importing it. If you have already moved or deleted
an inverter, check the original order before proceeding. The ECU cannot
detect a mismatch in those records.

New daily records include serial numbers. Before changing the list, the ECU
converts older records using the current order. This needs room for a temporary
copy. If conversion fails, keep your backups and check available storage.
Removing an inverter moves the last inverter into the empty slot. Check any
slot-based Modbus or API settings afterward. Site totals include production
from removed units, shown in the CSV under `retired_wh`.

**Keep the original backups before upgrading.** Older firmware cannot read
the new history format. A newer backup can contain both formats until all
old records have been converted.

### Restore settings

1. Sign in as `admin` and open **Menu > Settings backup**.
2. Choose the settings `.json` file (maximum 32 KB).
3. Leave **Restore Wi-Fi credentials, hostname and IP settings** unchecked to
   keep the board's current connection. Check it only if you want the saved
   network settings and know how to reconnect afterward.
4. Leave **Restore antenna board and GPIO settings** unchecked unless the
   saved wiring matches this board.
5. Select **Validate and preview**. Check the ECU_ID, inverter count and radio
   address. Preview does not change settings.
6. Select **Restore settings and restart**, then accept the confirmation.
   In v1.5.1 the ECU waits for the current radio operation and saves today's
   production, if any, before staging the restore. This preserves the daily
   total on the same installation. The live graph and hourly buckets reset.
7. Wait for restart. Sign in with the **administrator password from the backup**.
   That password is restored even when the network checkbox is off.
8. Check the inverter list, time, antenna choice and polling.

If validation fails, keep the original file and read the error. Do not edit the
checksum to bypass validation. If power fails during restore, the ECU keeps a
pending restore file and retries at boot. If startup stops, save the serial
error and troubleshoot storage; do not erase the pending restore.

### Restore production history

1. Open **Menu > Energy history** and download a backup of any history currently
   on the destination board that you want to keep.
2. In **Restore history**, choose the **restorable `.bin` backup**, not the CSV,
   settings JSON, or firmware `.bin`.
3. Submit the restore and accept its confirmation. Wait for the success message.
4. Check several dates and inverter totals in the daily table.

Restore **replaces** all finished daily records.
**Today's total, hourly chart and operating statistics are cleared.** Restore
also deletes the separate **Save today to flash now** checkpoint on that board.
Saving today first therefore does **not** protect it from a history restore.

An empty **today** after restore is normal. A zero-byte backup means there
were no saved days when you downloaded it. Confirm an empty restore only if
you want to clear the destination history. Otherwise cancel and check the file.

To keep a readable record of today, download CSV before restoring. CSV cannot
be imported back. If possible, wait for the local day to finish and download a
new history backup before moving to another board. For a normal same-layout
OTA upgrade, use the checked daily-save option and **do not restore history**
unless you actually need to replace its records.

The ECU checks the uploaded records before replacing its history. Keep the
backup if an upload fails and check available storage, especially when moving
from 8 MB to 4 MB. **Permanently wipe history** is not part of a normal restore or upgrade.

## Replace a failed ECU board

1. If the old ECU still works, download fresh settings and history backups.
   Keep the MQTT broker's retained data too if you use Home Assistant MQTT.
2. **Turn the old ECU off.** Two powered ECUs must not use the same installation
   identity at the same time.
3. Install firmware on the replacement board and set up its Wi-Fi. It is okay
   if the fresh board creates a temporary new ECU_ID.
4. Restore the old settings JSON. This replaces the temporary ECU_ID with the
   **saved original ECU_ID** and restores the original radio IEEE address and
   pairing records. Keep network and antenna restore unchecked unless you
   specifically want those saved settings on this board.
5. Sign in using the old backup's password. Check the previewed/restored ECU_ID
   and inverter list. The replacement board keeps its own Wi-Fi MAC address,
   so the router may give it a different IP address.
6. Restore the matching history `.bin`. Check the original slot order first.
7. Check recent polling in daylight. Pairing records are restored, but continuity
   on every hardware/inverter combination has not yet been field-tested. If an
   inverter does not respond, inspect diagnostics and pair that inverter again.
8. For Home Assistant MQTT, keep the original broker and its retained energy
   checkpoint. The restored ECU_ID lets the new board recover those counters
   and use the same discovery identities. See [counter recovery](HomeAssistant.md#mqtt-backups-and-counter-recovery).

Without a settings backup, a new board cannot automatically recover the old
ECU_ID, radio identity or pairing records. A history backup alone is not enough;
you will need to configure and pair the inverters again. Do not copy a complete
flash image to a different board as a substitute for settings restore.

## Understand ECU_ID

Saving a different ECU_ID schedules a restart. Wait for it to finish before
pairing or sending commands. The radio and Home Assistant then use the same
new identifier. Changing it can break existing pairings and create a separate
set of Home Assistant entities.

ECU_ID is this installation's 12-character hexadecimal identifier. It is used
in inverter pairing, polling and control, and in Home Assistant MQTT identities.
It is separate from the board's Wi-Fi MAC address and its radio IEEE address.

On a fresh installation, firmware replaces the old default `D8A3011B9780` with
a random ID and saves it. It only does this when **no pairing records exist**.
Existing custom IDs and paired installations keep their current ID. Reboots,
OTA and same-layout application-only USB updates keep the saved ID.

Settings backup includes ECU_ID. Settings restore puts that value back before
the radios start, including on a replacement board. Do not manually change an
ID on a working paired installation. A full erase without a settings restore
can create a new installation identity. The legacy MQTT client ID still follows
the board MAC; Home Assistant's separate client ID follows ECU_ID.

## Connect Home Assistant

Use the consolidated [Home Assistant guide](HomeAssistant.md) for MQTT discovery,
Energy dashboard setup, power limits, broker backups and the read-only Modbus
alternative. It includes copy-ready Modbus YAML and troubleshooting.

Under **Menu > MQTT**, turn on **Enable/Disable Home Assistant**. You can
keep Domoticz on the same broker with its existing topics and message format.

## Troubleshooting

For intermittent failures, follow [Polling diagnostics](POLL-DIAGNOSTICS.md).
The flight recorder is off by default.

- **No fresh readings?** Check daylight, time/location, signal, inverter power
  and the last poll time. The default poll interval is five minutes.
- **Night Mode** shows zero watts overnight and keeps recorded energy.
  Without a valid clock and location, the ECU polls around the clock.
- **Output limit** on YC600, QS1 and DS3 is 20 to 500 W **per connected
  input**. QT2 has no limit control. A 100 W request on two inputs is about
  200 W total. The 500 W setting requests normal maximum output.
- **Before updating**, download the current report and any crash dump.
  Only the 8 MB release bundle includes the matching `.elf` for crash
  analysis. The optional flight recorder writes once a minute while enabled.
  Leave it off when you do not need it. Live trace and hourly statistics stay in RAM.
- **Grid protection** changes inverter protection limits. Use only
  utility-approved values. **Check profile readback**
  reports a count. It doesn't show the individual settings. YC600 writes
  are disabled.
- **For remote access**, use a trusted network or VPN. Do not expose the ECU directly
  to the Internet. Web passwords do not secure Modbus or the MQTT broker.

## Developer and reference documents

- [AGENTS.md](AGENTS.md): repository guidance for coding agents.
- [DEVELOPMENT.md](DEVELOPMENT.md): source builds, Windows helpers, architecture
  and release packaging. Dependency versions and CI commands live in
  [.github/workflows/build.yml](.github/workflows/build.yml).
- [BUILD-VERIFIED.md](BUILD-VERIFIED.md): completed checks and hardware limitations.
- [SUNSPEC.md](SUNSPEC.md): Modbus register map.
- [LIMITATIONS.md](LIMITATIONS.md), [DEFERRED-WORK.md](DEFERRED-WORK.md): known gaps.
- [PORTING-NOTES.md](PORTING-NOTES.md), [SECURITY-AUDIT.md](SECURITY-AUDIT.md): radio
  implementation and protocol analysis.

## Credits and license

This independent community project started from
[`patience4711/ESP32-read-APS-inverters`](https://github.com/patience4711/ESP32-read-APS-inverters)
at commit `7b0ff63`. It is not affiliated with APsystems or Espressif.
See [ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md), [UPSTREAM.md](UPSTREAM.md) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for provenance and dependencies.
The application uses the inherited MIT [LICENSE](LICENSE).

For communication-mode fallback and optional pairing traces, see [Pairing and log collection](PAIRING.md).
