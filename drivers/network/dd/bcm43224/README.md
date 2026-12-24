# Broadcom BCM43224 Wi-Fi driver

An NDIS 6.20 miniport for PCIe adapters with the hardware ID `PCI\VEN_14E4&DEV_4353`.

**It does not provide Wi-Fi yet.** It identifies the adapter, writes what it found to the debug log, and then refuses to start with `NDIS_STATUS_NOT_SUPPORTED` (`0xc00000bb`). The adapter is therefore expected to show a problem in Device Manager.

## Status

| Part | State |
|---|---|
| Map the registers and check the chip | Done |
| List the chip's cores from the enumeration ROM | Done |
| Read the MAC address from the SPROM | Done |
| Boards that keep this data in OTP instead of an SPROM | Refused with `no SPROM` |
| 802.11 core, radio, scanning, connecting, sending and receiving | Not started |

## Building

The driver is off by default. Configure with `-DENABLE_BCM43224=ON`, or select *Broadcom BCM43224 PCIe Wi-Fi driver (identification only)* in lntconfig, and build an image as described in [INSTALL.md](../../../../INSTALL.md). `ninja bcm43224` builds the driver alone.

## Testing

The enumeration ROM and SPROM parsers are in `chip.c` and have a host test:

```sh
cmake -S submodules/host-tests -B <build folder>
cmake --build <build folder> --target bcm43224_chip
ctest --test-dir <build folder> -R bcm43224
```

What has been tested so far:

- The host test passes, also with the address and undefined behavior sanitizers.
- The amd64 driver loads and unloads in QEMU, and refuses a device that is not a BCM43224.
- With a simulated chip in QEMU, the driver identifies it, lists its cores, reads its address and stops as described above.

It has not been tested on a real adapter yet.

## Testing on a real adapter

1. Build a debug `LiberNT.img` with the driver, write it to a USB drive and boot the PC from it. Writing the image erases the drive.
2. Shut down after a minute or two on the desktop.
3. Read `lastboot.log` in the root of the drive's LiberNT partition from another system. `prevboot.log` is the boot before it; older logs are not kept.

An adapter that was read completely gives lines of this form:

```
BCM43224: chip 43224 revision <n>, <n> cores
BCM43224: core <n> id 0x<id> revision <n> base 0x<address> wrapper 0x<address>
BCM43224: SPROM revision <n>, address <MAC address>
BCM43224: initialization ends with 0xc00000bb
```

A line before the last one says why identification stopped, if it did. The log contains the adapter's MAC address: remove it before you publish the log.

## Source

The chip access is derived from the ISC-licensed `brcmsmac` driver of Linux 3.2. Do not add code from GPL-licensed Linux drivers such as `b43` or `bcma`.
