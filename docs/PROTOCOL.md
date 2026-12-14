# Darmoshark power protocols (the battery slice)

This is the only part of the vendor protocols the module needs: the power
queries and response layouts for both Darmoshark chip families.
`darmoshark_protocol.h` holds the shared C implementation and
`tests/protocol_test.c` pins the wire facts.

## Nordic family (`1915`)

The reverse-engineering for the Nordic (`1915`) family lives in OpenLogi's
Darmoshark branch (`crates/openlogi-device/src/darmoshark.rs` and
`docs/DARMOSHARK.md`).

### Transport

- Configuration collection: usage page `0xff0a`, usage `0x0001`.
- Non-numbered 64-byte input/output report pair.
- Output endpoint `0x04`, input endpoint `0x84` on the 1K NRF receiver
  (`1915:0723`). The wired mouse (`1915:073c`) exposes the same collection.

### Frame layout

Every command is a 64-byte output report:

| Byte | Meaning |
|---|---|
| `0` | Operation type (`0..63`); bit 6 (`0x40`) = 2.4 GHz work mode |
| `1` | Packet index / sub-index |
| `2` | Command opcode |
| `3` | Sub-command |
| `4..62` | Payload |
| `63` | Checksum: the whole report sums to `0xa1` mod 256 |

The checksum byte is `0xa1 - (sum(bytes[0..62]) & 0xff)`.

`0x40` is set when the command goes through the 2.4 GHz receiver; the wired
device expects bit 6 clear.

### Power query

`cmd_power = [1, 0, 129, 1]` followed by the checksum:

- type `0x01` (`GET_POWER`)
- sub `0x01`
- opcode `129` (`BASE_INFO`)
- payload zeroed
- checksum byte `30`

With the 2.4 GHz bit the first byte is `0x41`.

The response is a 64-byte input report. Match it with
`(resp[0] & 0x3f) == 0x01 && resp[3] == 0x01` — the device echoes the
work-mode bit, so mask it.

The handshake response already carries the power fields; the module sends the
same command for each poll.

### Response layouts

The device family has two layouts. Detect `dms_v2` from the response itself:

```text
dms_v2 = (resp[6] == 0x15 && resp[7] == 0x19)
```

| Field | `dms` | `dms_v2` |
|---|---|---|
| charging state | `resp[5]` | `resp[10]` |
| battery percentage | `resp[6]` | `resp[11]` |
| active profile | `resp[7]` | `resp[12]` |
| max report-rate index | `resp[10]` | `resp[5]` |

Only the percentage is used. A value above 100 is not a reading; the module
keeps its last known value. The charging-state byte is not mapped yet, so the
power supply reports `POWER_SUPPLY_STATUS_UNKNOWN` rather than guessing.

## Telink family (`248a`)

The Telink (`248a`) `dms` contract is documented in
[Barba2k2/darmoshark-m3-configurator](https://github.com/Barba2k2/darmoshark-m3-configurator)
and verified in
[swarlex/SwarlexBattery](https://github.com/swarlex/SwarlexBattery).

### Transport

- Configuration / DFU collection: usage page `0x008c`, usage `0x0001`.
- Feature report `0x51`: 21 bytes total (`[0] = 0x51` report ID + 20-byte
  payload).
- Exposed by wired mice (`248a:ff10` N3, `248a:ff12` M3, `248a:ff18` M3S) and
  by the 2.4 GHz receivers (`248a:ff30` 1K RF Dongle, `248a:ff31` RF-2K-Link).

### Power query and buffer priming

Send `[0x51, 0x06, 0x00, ...]` (`SET_REPORT` on feature report `0x51`, opcode
`0x06` = identify + battery) and poll `GET_REPORT` on feature report `0x51`
until `resp[0] == 0x51 && resp[1] == 0x06`:

- **Wired**: send `0x06`, wait 80 ms, read feature `0x51` (up to 3 attempts).
- **2.4 GHz receiver**: replies land in the feature buffer, which retains the
  previous reply. If `GET_REPORT` already shows `resp[1] == 0x06`, send the
  bond read opcode `0x03` (`[0x51, 0x03, 0x00, ...]`, answered locally by the
  receiver) and wait up to 800 ms for `resp[1] == 0x03` before sending `0x06`
  and waiting up to 1.5 s for `resp[1] == 0x06`. A sleeping mouse does not
  answer `0x06`, preventing stale readings from appearing fresh.

### Response layout

| Byte | Meaning |
|---|---|
| `0` | Report ID (`0x51`) |
| `1` | Echoed opcode (`0x06`) |
| `2` | Status (`1` = ok) |
| `4..5` | Mouse VID (little-endian) |
| `6..7` | Mouse PID (little-endian) |
| `8..9` | Firmware version (little-endian) |
| `11` | Battery percentage (`1..100`; `0` means no reading) |

Values of `0` or above `100`, or responses with `resp[2] != 1`, are ignored.

## M4K family (`2023`)

Used by the M3 4K Mouse when wired (`2023:f008`) and by its 2.4 GHz receiver
(`2023:f006`). Both expose the same request and reply. The vendor's bootloader
PIDs (`2023:f007`, `2023:f005`) are not handled.

### Transport

- Vendor collection: usage page `0xffff`, usage `0x0000`, on the third HID
  interface (`0003:2023:F006.*/input2`). Its report descriptor starts
  `06 ff ff 09 00 a1 01`.
- One 64-byte feature report with no report ID. The module sends and reads it
  as a 65-byte buffer whose byte 0 is the report ID `0x00`.

### Battery query

Request, 65 bytes:

| Byte | Value |
|---|---|
| `0` | `0x00` (report ID) |
| `3` | `0x02` |
| `4` | `0x02` |
| `6` | `0x83` |
| others | `0x00` |

Send it with `SET_REPORT` (feature), wait about 30 ms, then read the feature
report with `GET_REPORT` (feature) into a 65-byte buffer.

Reply, 65 bytes, captured from the dock:

```text
00 a1 00 02 02 00 83 00 64 00 ...
```

| Byte | Meaning |
|---|---|
| `0` | Report ID (`0x00`) |
| `3`, `4`, `6` | Echo of the request (`0x02`, `0x02`, `0x83`) |
| `7` | Charge state. Not decoded yet (`0x00` on the dock, `0x01` wired) |
| `8` | Battery percentage (`0x64` = 100%) |

Values `0` and above `100` are ignored, as in the Telink family. Replies that do
not echo bytes `3`, `4` and `6` are ignored.

### Source

The request and offsets come from `GetBattery` in the vendor's Windows driver
(`DriverCore.exe`, extracted from the M3 4K Mouse driver package). They were
confirmed against the dock on Linux with one captured reply.

## What the module does with it

1. Every `poll_ms` (default 60 s; `retry_ms` until the first successful read),
   send the family's power query and wait up to 1.5 s for a matching response.
2. Parse the percentage (valid values 0–100 on Nordic, 1–100 on Telink).
3. On the first successful read, register a `power_supply` named
   `darmoshark_battery_N` with `type=Battery`, `scope=Device`,
   `model_name=Darmoshark ...`, and `capacity=<percentage>`.
4. Call `power_supply_changed()` when the percentage changes, so UPower emits a
   property update. Charging state stays `unknown`.
