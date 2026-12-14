# Handoff, 2026-12-14

This branch holds notes only. Do not merge it.

## Branches on the fork

| Branch | Contents |
|---|---|
| `fix-p9-fullscreen` | PR LiberNT/LiberNT#2273 at `6a2e7da3cfd`: merged with master `2070f101e3a`, plus the `DwmFlush` fix. Tested. Conflicts with master again |
| `wip-p9-merge` | `16761c0f765`: the above merged with master `dba8c1a07a6`. Compiles, not tested (see below) |
| `fix-noactivate-setwindowpos` | No-activate change and test, not ready |
| `ci-p9-merge` | Temporary CI branch with a trimmed workflow; delete when done |

## #2273

### DwmFlush fix (`6a2e7da3cfd`)

`layered_flush` failed with `DwmFlush` returning `0x800705b4` after five seconds. The frame code
(`IntCompositionDwmGetFrame`) leaves out a layered window that has no attributes and no kept picture, but
`IntCompositionDwmFlush` still waited for it. Both now use `IntCompositionLayeredWithoutPicture` in
`composition.c`, so they leave out the same windows.

Runs, clang amd64 debug, native QEMU/KVM on Linux:

| Code | `layered_flush` | `LayeredWindowAlpha` |
|---|---|---|
| CI run 49120531694, before the fix | 1 failure of 9 | 1 failure of 41 |
| fix, before the first merge | 0 of 9 | 0 of 41 |
| fix, after the merge with `2070f101e3a` (pushed) | 0 of 9 | 0 of 41 |
| after the merge with `dba8c1a07a6` | not run: boot hung, see below | not run |

Not run: the other `dwmstack_apitest` tests, i386, arm64, riscv64, cppcheck.

### Second merge (`16761c0f765`)

Master gained 470 commits while the first merge was tested, so the PR conflicts again. The second merge
resolves it:

- `dwmstack/CMakeLists.txt`, `testlist.c`: master's new tests plus `layered_flush`.
- `window.c`, `GWL_EXSTYLE`: a `WS_EX_LAYERED` change calls master's `IntLayeredOnStyleChange` and
  `IntLayeredChangeEnd` and this branch's `IntCompositionOnLayeredStyleChange`. Leaving out the last one would
  keep a stale `KeepsPicture` on the composition entry.

It builds (`liberntimg`, `win32k`, both apitests), but its image did not boot in two runs, so it is not on
`fix-p9-fullscreen`.

### Boot hang in storage, from master

With master's latest code the boot stalls before the desktop: requests to disk 0:0:0 time out every
10 seconds (`storport\fdo.c:2273`), and NTFS fails on MFT record 68 (`Failed to find file at MFT ID 68`).
No bugcheck; the run ends at the 15-minute limit.

| Image | Disk timeouts | Boot |
|---|---|---|
| before the first merge | 0 | finished |
| after the merge with `2070f101e3a` | 6 | finished after about 2 minutes |
| after the merge with `dba8c1a07a6` | 44 | did not finish (2 runs) |

The cause is not known. Candidates among master's newer commits: the NTFS log replay changes
(`ce3e07e5360`, `fdf7e2321f9`, `d54a9de11bf`) and `3916ed8c2a9` (SCSIPORT), `caf171e8264` (PARTMGR).
This may also be why many runs under WSL2 got stuck.

Next:
1. Find the master commit that causes the hang (bisect with image builds and VM runs).
2. With a booting image, run `layered_flush` and `LayeredWindowAlpha` on `wip-p9-merge`, then push it to
   `fix-p9-fullscreen` and reply to the review.
3. Merge master again first if it has moved.

### Build break in master

`hal_apitest` does not compile on amd64 since `1170f8448dc`: `hal/arch/common/generic/fdtpnp.c` uses
`DPFLTR_DEFAULT_ID`, and `modules/rostests/apitests/hal/FdtPnp.c`, which includes it, does not include
`dpfilter.h`. The image builds above added `#include <dpfilter.h>` after `<libernt/fdtlib.h>` in `FdtPnp.c`,
uncommitted, and removed it afterwards. It is a one-line fix for a separate PR.

## No-activate change (`fix-noactivate-setwindowpos`)

Unchanged since 2026-12-13.

- `user32_apitest NoActivateWindowPos`: Windows 11 91 checks, 0 failures; LiberNT 91 checks, 2 failures
  ("hide above a no-activate window"). Image: CI run 49055533915.
- Likely cause (not verified): the hide path skips `WS_EX_NOACTIVATE` windows in `ActivateOtherWindowMin` and
  `co_WinPosActivatePreviousForeground` in `winpos.c`.
- Before changing them, measure on Windows 11 what happens when the hidden window is a normal one.

## Running the tests

The CI images contain no apitests. Build `user32_apitest` and `dwmstack_apitest` and put them in `<dir>/bin-<name>/`:

    bash vmrun.sh <dir> <LiberNT.img> <name> user32_apitest.exe:LayeredNoAttributes dwmstack_apitest.exe:layered_flush

Results land in `<dir>/res-<name>/`. It needs qemu, KVM, OVMF, `mtools`, `sfdisk` and `mkfs.vfat`. It needs
`sudo` only when `/dev/kvm` is not open to the user. It finds the OVMF files at the Ubuntu or the Arch/Manjaro
path. A boot with less than 1000 bytes of serial output after 180 seconds counts as a firmware hang and is
retried; 90 seconds cut off boots that were only slow.

Each VM run needs approval.
