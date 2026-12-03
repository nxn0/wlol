# BCM4313 Wi-Fi driver test

## The card
Broadcom BCM4313 (PCI 14e4:4727, subsystem 14e4:051b), 802.11 core rev 24,
LCN-PHY rev 1 (expected), radio 2064, 2.4 GHz only.

## b43 (main target): `~/Projects/b43-work/b43`

Upstream b43 v7.2.11 plus two commits:

1. **Calibration.** b43 never calibrated the LCN-PHY. It now runs TX IQ/LO and
   RX IQ calibration at PHY init, like `wl`. The code is ported from brcmsmac,
   and the sequence and constants were checked against `wl` in Ghidra.
   Where they differ it follows `wl`. TX power is left exactly as b43 sets it.
   A failed calibration keeps the old correction.
   Module option `lcncal=0` turns it off for comparison.
2. **Board setup.** b43 only configured external-PA boards. Other BCM4313
   boards ran with no TX gain table and no antenna switch table. Now all five
   board variants are set up. The internal-PA tables are byte-identical to
   `wl`'s. The kernel log line `LCN-PHY board: ...` says which variant your
   card is.

**Firmware:** `~/Projects/b43-work/fw-extract/extract_lcn_fw.py` extracts
`ucode24_lcn.fw`, `lcn0initvals24.fw` and `lcn0bsinitvals24.fw` from your
`wl.ko` into `fw-extract/out/b43/`. The test script points the kernel at
that folder temporarily; nothing is installed in `/lib/firmware`.

**Still missing compared to `wl`:** hardware TX power control (TSSI), PA
predistortion calibration (wl redoes it on every channel change),
interference (ACI) mitigation, noise measurement. Upstream also marks b43's
LCN support "BROKEN, crashes driver" without saying why; I found no missing
PHY op that would explain it, so the kernel log from the test will tell.

Your stock kernel doesn't build b43's LCN code (`CONFIG_B43_PHY_LCN` is off),
so `b43.ko` here is built with it forced on.

## brcmsmac (secondary): `~/Projects/brcmsmac-work`
brcmsmac with the calibration bugs found while comparing it with `wl`.

## How to test (needs Ethernet plugged in)

```
ip -br addr show enp3s0        # must show an address
sudo ~/Projects/wifi-test/test-drivers.sh
```

Order: `wl`, `b43-patched-nocal`, `b43-patched`, `brcmsmac-stock`,
`brcmsmac-patched`. To run only some: `sudo ./test-drivers.sh wl b43-patched`.
It refuses to start without Ethernet and always switches back to `wl`.
Results: `~/Projects/wifi-test/results-<date>.txt`.

If Wi-Fi doesn't come back: `sudo modprobe -r b43 brcmsmac bcma; sudo modprobe wl`.

## VM
Not possible on this laptop: the firmware has no DMAR (VT-d) table, so there
is no IOMMU to pass the card through, whatever the BIOS virtualization setting.
