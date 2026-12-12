# SunSpec Modbus/TCP

The server is enabled by default and can be switched off under **Menu > Polling
and access**. When enabled, the ESP32-C6 listens on TCP port 502 and exposes a
read-only SunSpec chain at holding-register address 40000. Modbus function
codes 03 and 04 are supported.
The server copies one complete register bank per request. Reading the cache
doesn't trigger an inverter poll.

| Unit ID | Device |
|---:|---|
| 1 | Aggregate of all configured inverters |
| 2 | Inverter index 0 |
| 3 | Inverter index 1 |
| 4-10 | Inverter indexes 2-8 |

Each non-QT2 unit contains the `SunS` marker, Common Model 1, single-phase Inverter
Model 101 and the end model. Model 101 publishes AC current, voltage, power,
frequency, recorded accumulated energy, combined DC values, cabinet temperature
and operating state. Unsupported points use SunSpec not-implemented sentinels.

Common Model 1 `Vr` contains the queried inverter firmware version for units
2-10. Unit 1 contains the ESP32 bridge firmware version because a fleet may
contain different inverter versions. The following offsets count from the start of the chain.

| Offset | Point | Meaning |
|---|---|---|
| 84 | AC watts | Signed watts or `0x8000` when unavailable |
| 94 and 95 | WH | Recorded energy in Wh, high word first |
| 101 | DC watts | Signed watts or `0x8000` when unavailable |
| 108 | Operating state | 4 producing, 8 online at zero power, 2 offline or night |

A failed poll, a different serial in the same slot or an expired reading
makes live power unavailable. Readings expire after twice the poll interval
plus ten seconds, with a minimum of one minute. Unit 1 needs a fresh sample
from every configured inverter. A missing sample makes both power registers
read `-32768` as signed integers. Night mode reports zero watts.

`WH` counts energy recorded by the ECU. It includes completed days and
today's total even when watts are unavailable. Unit 1 also includes energy
from removed inverters. A restart can lose the unsaved part of today.
Restoring history replaces completed days and clears today. A wipe starts
the counter over. Clients should check for decreases after each of these
events. After a deletion, verify the serial in Common Model 1 before
attributing a unit's next reading to the same inverter.

The server accepts normal 40000 addressing and clients that strip the 4xxxx
reference and request address 0. It also detects clients that begin at 40001
and applies their one-register offset for that TCP connection.

## QT2

QT2 per-inverter units expose three-phase Model 103, using the same register
offsets as Model 101. QT2 voltage reference and phase order are unverified,
so line-to-line registers 77/78/79 and phase-to-neutral registers 80/81/82
all contain `0xFFFF`. AC current is also unavailable. Unit 1 remains aggregate
Model 101; when QT2 is configured, AC current and voltage are unavailable there
too. The unverified reported AC readings remain available through HTTP, MQTT
and diagnostic captures.
QT2 counter scaling has a DC-injection reference test; grid-side power and
energy accuracy remain unverified. See [QT2.md](QT2.md).

## Home Assistant

Home Assistant's built-in Modbus integration can read aggregate and per-inverter
power and energy without HACS. See [HomeAssistant.md](HomeAssistant.md) for a
complete `configuration.yaml` example and Energy dashboard instructions.

The server does not implement SunSpec control models or any Modbus writes. Inverter
power limiting is available through the authenticated web/API paths and the
optional Home Assistant MQTT number entity. Grid-profile actions remain in the
web/API paths. Neither control is available through Modbus.
