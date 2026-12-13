# Handoff, 2026-12-13

This branch holds notes only. Do not merge it.

## Branches on the fork

| Branch | Contents |
|---|---|
| `fix-p9-fullscreen` | PR LiberNT/LiberNT#2273, unchanged, still conflicting with master |
| `wip-p9-merge` | #2273 merged with master `1c4b83c4d23`, plus the `layered_flush` test |
| `fix-noactivate-setwindowpos` | No-activate change and test, not ready |
| `ci-p9-merge` | Temporary CI branch with a trimmed workflow; delete when done |

Master has moved past `1c4b83c4d23`; merge again before updating the PR.

## #2273 (`wip-p9-merge`)

Run on the CI image of `ci-p9-merge` (run 49120531694, same sources as `wip-p9-merge`), clang amd64 debug, QEMU/KVM in WSL2:

- `FrameChangeUpdateRegion` 41/41, `LayeredNoAttributes` 18/18.
- `dwmstack_apitest layered_flush`: 1 failure of 9, `DwmFlush` returns `0x800705b4`. Windows 11: 9 checks, 0 failures.
- `LayeredWindowAlpha`: 1 failure of 41, same code, from its show-before-update case.
- `ForegroundAfterHide` and `ForegroundLastInput` skipped. The other controls had 0 failures.
- Not run: `dwmstack_apitest` other than `layered_flush`, i386, arm64, riscv64, cppcheck.

Likely cause (from reading the code): `IntCompositionDwmFlush` in `composition.c` waits for a layered window that
`IntCompositionDwmGetFrame` skips because it has no picture, so it is never published.

Next: make the flush leave out the same windows the frame skips, rebuild, rerun `layered_flush` and
`LayeredWindowAlpha`, then commit the merge to `fix-p9-fullscreen` and reply to the review.

## No-activate change (`fix-noactivate-setwindowpos`)

- `user32_apitest NoActivateWindowPos`: Windows 11 91 checks, 0 failures; LiberNT 91 checks, 2 failures
  ("hide above a no-activate window"). Image: CI run 49055533915.
- Likely cause (not verified): the hide path skips `WS_EX_NOACTIVATE` windows in `ActivateOtherWindowMin` and
  `co_WinPosActivatePreviousForeground` in `winpos.c`.
- Before changing them, measure on Windows 11 what happens when the hidden window is a normal one.

## Running the tests

The CI images contain no apitests. Build `user32_apitest` and `dwmstack_apitest` and put them in `<dir>/bin-<name>/`:

    sudo bash vmrun.sh <dir> <LiberNT.img> <name> user32_apitest.exe:LayeredNoAttributes dwmstack_apitest.exe:layered_flush

Results land in `<dir>/res-<name>/`. It needs qemu, KVM, OVMF, `mtools`, `sfdisk` and `mkfs.vfat`.
Under WSL2, QEMU segfaulted or hung in firmware in several runs; the script retries. Native Linux is untried.
CI artifacts expire, so rebuild from the branch if a download is gone.
