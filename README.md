# darmoshark-battery

A minimal, standalone Linux kernel module (DKMS) that exposes a **Darmoshark
(MOJI)** mouse battery as a standard `power_supply` device.

Logitech mice show their battery in desktop battery widgets because the kernel's
`hid-logitech-hidpp` driver registers `hidpp_battery_N`; UPower then hands it to
Solid/KDE. Darmoshark's receivers have no such kernel driver, and UPower has no
userspace API for adding a device. This module speaks the vendor's battery
query on the configuration collection (`usage page 0xff0a` on Nordic devices,
`usage page 0x008c` feature report `0x51` on Telink devices) and registers a
peripheral `power_supply`, so the battery appears in the same places:

```text
mouse -> vendor HID channel -> darmoshark_battery -> power_supply -> UPower -> Solid -> KDE Power & Battery
```

## Supported hardware

| USB ID | Device |
|---|---|
| `1915:073c` | Darmoshark M3S Pro (wired) |
| `1915:0723` | Darmoshark M3S Pro (2.4 GHz, 1K NRF receiver) |
| `248a:ff12` | Darmoshark M3 (wired) |
| `248a:ff18` | Darmoshark M3S (wired) |
| `248a:ff10` | Darmoshark N3 (wired) |
| `248a:ff30` | Darmoshark M3 / M3S / N3 (2.4 GHz, 1K Telink receiver) |
| `248a:ff31` | Darmoshark M3 / M3S / N3 (2.4 GHz, 2K Telink receiver) |
| `2023:f008` | Darmoshark M3 4K Mouse (wired) |
| `2023:f006` | Darmoshark M3 4K Mouse (2.4 GHz receiver) |

## Requirements

- Linux with `CONFIG_HIDRAW` (the module keeps the configuration interface's
  hidraw node available for other tools).
- Kernel headers for the running kernel and DKMS.
- On Arch: `sudo pacman -S --needed linux-headers dkms`. `linux-headers` pulls
  the BTF tools (`pahole`, `libelf`) the module build needs; `bc` is only used
  when building or preparing a kernel tree from source, not for this external
  module.

The module is GPL-2.0-or-later.

## Install (DKMS)

Run from this repository (the directory is named `darmoshark-battery`, which is
the DKMS package name):

```sh
make test          # protocol vectors, host only
make               # build the module (needs linux-headers)

sudo dkms add .
sudo dkms build darmoshark-battery/0.1.0
sudo dkms install darmoshark-battery/0.1.0
sudo modprobe darmoshark_battery
```

Load it at boot:

```sh
printf 'darmoshark_battery\n' | sudo tee /etc/modules-load.d/darmoshark-battery.conf
```

The module takes the receiver's configuration interface over from `hid-generic`
without a reboot; only that interface is reprobed. The mouse/keyboard/consumer
interfaces of the same VID/PID keep working.

### Arch Linux (AUR)

`packaging/aur/` provides the `darmoshark-battery-dkms-git` package. It installs
the module source into `/usr/src/darmoshark-battery-<tag>/` and lets the Arch
`dkms` pacman hook build it for every installed kernel — no `.install` script.
The package source is <https://github.com/ayasaki-exs/darmoshark-battery>; see
[packaging/aur/README.md](packaging/aur/README.md) for building and submitting
it.

## Verify

```sh
journalctl -k | tail -30
cat /sys/class/power_supply/darmoshark_battery_0/{capacity,status,scope,model_name}
upower -e | grep darmoshark
upower -d
```

`upower -d` should list a device whose `model` is `Darmoshark ...` and whose
`percentage` matches the mouse. KDE's tray **Power and Battery** applet then
lists it.

The percentage is the only mapped field: the protocol's charging-state byte is
not decoded yet, so `status` stays `unknown`.

## Protocol diagnostic

Read the device directly, without the module:

```sh
make probe
sudo ./build/darmoshark-probe
```

It finds the configuration hidraw node (`0xff0a` on Nordic or `0x008c` on
Telink), sends the power query, and prints the percentage and response layout
(`dms`/`dms_v2` on Nordic, `telink_dms` on Telink). It needs write access to
the node (root, or a hidraw udev rule for `1915:0723`/`073c` or `248a:*`).

## Uninstall

```sh
sudo modprobe -r darmoshark_battery
sudo rm /etc/modules-load.d/darmoshark-battery.conf
sudo dkms remove darmoshark-battery/0.1.0 --all
```

## Protocol reference

- **Nordic (`1915`, usage page `0xff0a`)**: frame layout, checksum and
  `dms`/`dms_v2` response offsets were reverse-engineered and verified in the
  OpenLogi Darmoshark branch (`crates/openlogi-device/src/darmoshark.rs`,
  `docs/DARMOSHARK.md` — <https://github.com/ayasaki-exs/OpenLogi/tree/feat/darmoshark-driver>).
- **Telink (`248a`, usage page `0x008c` feature report `0x51`)**: documented in
  <https://github.com/Barba2k2/darmoshark-m3-configurator> and verified in
  <https://github.com/swarlex/SwarlexBattery>.

See [docs/PROTOCOL.md](docs/PROTOCOL.md). `darmoshark_protocol.h` is the single
C implementation here; `make test` pins the wire vectors.

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
