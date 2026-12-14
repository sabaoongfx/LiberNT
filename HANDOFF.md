# Handoff, 2026-12-14

This branch holds notes only. Do not merge it.

## Branches on the fork

| Branch | Contents |
|---|---|
| `fix-p9-fullscreen` | PR LiberNT/LiberNT#2273 at `6a2e7da3cfd`: merged with master `2070f101e3a`, plus the `DwmFlush` fix. Tested. Conflicts with master again |
| `wip-p9-merge` | On the fork: `16761c0f765`, the second merge, never run. Locally it is `82e61503e6f`, tested (see below), not pushed yet |
| `fix-noactivate-setwindowpos` | No-activate change and test, not ready |
| `ci-p9-merge` | Temporary CI branch with a trimmed workflow; delete when done |

## #2273

### Review of 2026-12-13 (lpi, on `6a2e7da3cfd`)

| Request | State |
|---|---|
| Resolve the conflicts with master (DWM test registration, `ntuser/window.c`) | Merged master `4502bfd4ca9` locally (`82e61503e6f`), tested. Not pushed |
| `layered_flush.c`: check the brush and the client rectangle before drawing | Done in `7de83c77c12` |
| Stop the dependent assertion if `SetLayeredWindowAttributes` fails | Done in `7de83c77c12` |
| Give `layered_flush` results on Windows 11, master and the rebased candidate | Candidate done, master baseline and Windows 11 not run yet |

`7de83c77c12` checks each draw step in `FlushDraw` (brush, client rectangle, DC, `FillRect`). A failed draw or
`SetLayeredWindowAttributes` skips the `DwmFlush` assertion that depends on it, and a failed `RegisterClassW`
ends the test. A passing run still makes 9 checks.

### DwmFlush fix (`6a2e7da3cfd`)

`layered_flush` failed with `DwmFlush` returning `0x800705b4` after five seconds. The frame code
(`IntCompositionDwmGetFrame`) leaves out a layered window that has no attributes and no kept picture, but
`IntCompositionDwmFlush` still waited for it. Both now use `IntCompositionLayeredWithoutPicture` in
`composition.c`, so they leave out the same windows.

Runs, amd64, native QEMU/KVM on Linux (failures of checks run):

| Code | `layered_flush` | `LayeredWindowAlpha` |
|---|---|---|
| CI run 49120531694, before the fix | 1 of 9 | 1 of 41 |
| fix, before the first merge | 0 of 9 | 0 of 41 |
| fix, after the merge with `2070f101e3a` (pushed) | 0 of 9 | 0 of 41 |
| after the merge with `dba8c1a07a6` (`16761c0f765`) | not run: boot hung | not run |
| master `4502bfd4ca9`, CI image of run 49268057579, unpatched | not run yet | not run yet |
| after the merge with `4502bfd4ca9` (`82e61503e6f`), clang debug | 0 of 9 | 0 of 224, 1 skipped |
| Windows 11 | not run | not recorded here |

The master and candidate rows use the same test binaries, built from `82e61503e6f`. Master has added checks to
`LayeredWindowAlpha`, hence 224. The one skip is master's own (`8547ed5fd9a`, `LayeredWindowAlpha.c:659`, FIXME
"the compositor shows a layered window that has no picture yet"). That is close to what this PR fixes, so this
branch may let it pass; not tried.

Not run: the other `dwmstack_apitest` tests, i386, arm64, riscv64, cppcheck.

### Third merge (`82e61503e6f`, master `4502bfd4ca9`)

Conflicts:

- `dwmstack/CMakeLists.txt`: master's new `dx_client_extent.c` plus `layered_flush.c`.
- `composition.c`: master's new `IntCompositionHeld` next to `IntCompositionLayeredWithoutPicture`.
  `IntCompositionDwmFlush` now returns early while a composition is held, then leaves out layered windows
  without a picture.

`window.c`, `GWL_EXSTYLE` (from the second merge): a `WS_EX_LAYERED` change calls master's
`IntLayeredOnStyleChange` and `IntLayeredChangeEnd` and this branch's `IntCompositionOnLayeredStyleChange`.
Leaving out the last one would keep a stale `KeepsPicture` on the composition entry.

It builds on clang amd64 debug (`liberntimg`, `win32k`, both apitests) and booted on the third try (two firmware
hangs, which `vmrun.sh` retries).

### Boot hang in storage: fixed in master

With master `dba8c1a07a6` the boot stalled before the desktop: requests to disk 0:0:0 timed out every 10 seconds
(`storport\fdo.c:2273`), and NTFS failed on MFT record 68. The image of `82e61503e6f` (master `4502bfd4ca9`)
logged no such timeout and no MFT error, so no bisect was done. Which master commit fixed it is not known;
`c8b0b536bbf` (SCSIPORT) is in the range.

| Image | Disk timeouts | Boot |
|---|---|---|
| before the first merge | 0 | finished |
| after the merge with `2070f101e3a` | 6 | finished after about 2 minutes |
| after the merge with `dba8c1a07a6` | 44 | did not finish (2 runs) |
| after the merge with `4502bfd4ca9` | 0 | finished; tests ran and the guest shut down at 19.6 s of kernel time |

### Build break in master: fixed

`hal_apitest` did not compile on amd64 from `1170f8448dc` (missing `dpfilter.h` in
`modules/rostests/apitests/hal/FdtPnp.c`). Master now includes it, and it builds.

### Next

1. Record the master baseline row above.
2. Run `dwmstack_apitest layered_flush` (the binary from `82e61503e6f`) on Windows 11, elevated.
3. With approval: push `wip-p9-merge` (`82e61503e6f`) to `fix-p9-fullscreen`, and reply to the review with the
   table. Merge master again first if it has moved and conflicts.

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
