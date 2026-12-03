# wlol

Making the open b43 driver behave like Broadcom's proprietary `wl` on the
BCM4313 (PCI 14e4:4727, LCN-PHY, radio 2064).

| Path | What |
| --- | --- |
| `b43/` | b43 from Linux v7.2.11 + LCN-PHY calibration and full BCM4313 board setup (see commit history) |
| `brcmsmac/` | brcmsmac from Linux v7.2.11 + BCM4313 calibration fixes |
| `tools/extract_lcn_fw.py` | Extracts b43 LCN firmware (`ucode24_lcn`, `lcn0initvals24`, `lcn0bsinitvals24`) from your own `wl.ko` |
| `tools/test-drivers.sh` | Switches between wl / b43 / brcmsmac and measures throughput (needs Ethernet) |
| `tools/ghidra-scripts/` | Headless Ghidra scripts used to compare against `wl` |
| `docs/TESTING.md` | What changed, what's still missing vs `wl`, how to test |

Status: builds against Linux 7.2.11; not yet tested on hardware.

## Build

```
# b43 (LCN support is off in distro kernels, so force it on)
make -C /lib/modules/$(uname -r)/build M=$PWD/b43 \
     CONFIG_B43_PHY_LCN=y KCFLAGS=-DCONFIG_B43_PHY_LCN=1 modules

# brcmsmac
make -C /lib/modules/$(uname -r)/build M=$PWD/brcmsmac/brcm80211/brcmsmac modules

# firmware for b43, from your own wl.ko
python3 tools/extract_lcn_fw.py /path/to/wl.ko fw-out/b43
```

No Broadcom binaries, decompiled `wl` code or extracted firmware are in this
repository; generate the firmware locally from a `wl.ko` you have.

`tools/test-drivers.sh` uses absolute paths under `~/Projects/` on the
original machine; adjust the variables at the top for other layouts.

Driver code is GPL-2.0 (b43) and ISC (brcmsmac), as upstream.
