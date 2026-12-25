# Handoff, 2026-12-17

This branch holds notes only. Do not merge it. The browser work is in [BROWSER.md](BROWSER.md).

## Next

- #2273 is at `c35a884fe1a` (fifth merge, master `26b049ca441`). GitHub reports it mergeable; it is blocked
  only on review and on its [Build](https://github.com/LiberNT/LiberNT/actions/runs/49678034515), which waits for a
  maintainer to approve the fork workflow. The PR comment of 2026-12-16 links the previous run, 49521184073,
  which that push superseded.
- `c35a884fe1a` builds on amd64 (`liberntimg`, `user32_apitest`, `dwmstack_apitest`), and its VM run passes
  (2026-12-17, table below). Not done: i386 and arm64 builds.
- The Windows 11 `layered_flush` run is done: 9 checks, 0 failures (`win11/results/`, run with `win11/run-win11.cmd`
  on the binary whose SHA256 is `43f4ca3aa3f2d9d0d92d347636da1bd4d08655511fdff3bbcdf135723598e3a1`). It is posted
  on the PR.

## Branches on the fork

| Branch | Contents |
|---|---|
| `fix-p9-fullscreen` | PR LiberNT/LiberNT#2273 at `c35a884fe1a`: master `26b049ca441` merged in. Builds on amd64; VM run passes (2026-12-17). GitHub reports it mergeable (2026-12-16) |
| `wip-p9-merge` | Old: `16761c0f765`, the second merge, never run |
| `fix-noactivate-setwindowpos` | No-activate change and test, not ready |
| `ci-p9-merge` | Temporary CI branch with a trimmed workflow; delete when done |

## #2273

### Review of 2026-12-13 (lpi, on `6a2e7da3cfd`)

| Request | State |
|---|---|
| Resolve the conflicts with master (DWM test registration, `ntuser/window.c`) | Done; master `67010e673bd` merged in `bed08ad4d91`, then master `26b049ca441` in `c35a884fe1a`, pushed |
| `layered_flush.c`: check the brush and the client rectangle before drawing | Done in `7de83c77c12` |
| Stop the dependent assertion if `SetLayeredWindowAttributes` fails | Done in `7de83c77c12` |
| `layered_flush` results on Windows 11, master and the rebased candidate | Done for all three and posted (https://github.com/LiberNT/LiberNT/pull/2273#issuecomment-7753374854) |

lpi answered on 2026-12-15: keep the `DwmFlush` change (see below). lpi also ran `layered_flush` on a Windows 11
reference, master `67010e673bd` and the then head `bed08ad4d91`: 9 of 9 on each. The only open item is the PR's
[Build](https://github.com/LiberNT/LiberNT/actions/runs/49521184073), waiting for a maintainer to approve the fork
workflow; the 2026-12-16 comment asks for it. The push of `c35a884fe1a` started a new Build run,
[49678034515](https://github.com/LiberNT/LiberNT/actions/runs/49678034515), which waits for the same approval.

### `layered_flush` results

Same test binaries everywhere (stripped, from `82e61503e6f`). LiberNT runs: amd64, native QEMU/KVM on Linux,
2026-12-15.

| System | `layered_flush` | `LayeredWindowAlpha` |
|---|---|---|
| Windows 11 25H2, build 26200.10253, elevated, 2026-12-16 | 9 checks, 0 failures | not needed |
| master `4502bfd4ca9`, CI image of run 49268057579 | 9 checks, 0 failures | 224 checks, 0 failures, 1 skipped |
| master `4502bfd4ca9`, built locally with the candidate's configuration | 9 checks, 0 failures | 224 checks, 0 failures, 1 skipped |
| candidate `82e61503e6f` (master `4502bfd4ca9` merged in) | 9 checks, 0 failures | 224 checks, 0 failures, 1 skipped |
| `bed08ad4d91` (master `67010e673bd` merged in) | 9 checks, 0 failures (lpi's run) | not run |
| head `c35a884fe1a` (master `26b049ca441` merged in), 2026-12-17, test binaries built from the same head | 9 checks, 0 failures | 224 checks, 0 failures, 1 skipped |

One boot per image. The `c35a884fe1a` run booted cleanly on its tenth try: tries 1 and 9 hit the intermittent
storage hang (8 storport timeouts each), tries 2 to 8 hung in the firmware; the kept boot had 0 storport timeouts and
no bugcheck. The skip is master's own (`8547ed5fd9a`, `LayeredWindowAlpha.c:659`, FIXME "the
compositor shows a layered window that has no picture yet").

### DwmFlush fix (`6a2e7da3cfd`): keep it

Before the fix, `layered_flush` failed: `DwmFlush` returned `0x800705b4` after five seconds (CI run
49120531694, 1 of 9 checks). The frame code left out a layered window that had no attributes and no kept
picture, but `IntCompositionDwmFlush` still waited for it. The fix makes both use
`IntCompositionLayeredWithoutPicture` in `composition.c`.

Master `4502bfd4ca9` does not contain `6a2e7da3cfd`, yet it passes `layered_flush` (table above). Master's own
layered-window changes since then (`650aaa73a1d` to `94803738d05`) appear to remove the timeout there. The PR
still needs the exclusion: lpi rebuilt the PR without the three-line exclusion in `IntCompositionDwmFlush`, and
both `layered_flush` and `LayeredWindowAlpha` returned `0x800705b4`. The PR's visibility change needs it, even
though master passes without it.

### Merges

- Third merge (`82e61503e6f`, master `4502bfd4ca9`): conflicts in `dwmstack/CMakeLists.txt` and `composition.c`
  (master's `IntCompositionHeld` next to `IntCompositionLayeredWithoutPicture`; `IntCompositionDwmFlush` returns
  early while a composition is held, then leaves out layered windows without a picture).
- Fourth merge (`bed08ad4d91`, master `67010e673bd`): only `dwmstack/CMakeLists.txt` conflicted. Master added
  `replaced_buffer.c` and `screen_copy.c`; `layered_flush.c` is kept next to them.
- Fifth merge (`c35a884fe1a`, master `26b049ca441`, 2026-12-16): only `dwmstack/CMakeLists.txt` conflicted. Master
  added `minimized_buffer.c`; `layered_flush.c` is kept next to it. Master also changed `composition.c`,
  `window.c` and `winpos.c`, away from this PR's code; the PR's diff against master is the same as before.
- `window.c`, `GWL_EXSTYLE`: a `WS_EX_LAYERED` change calls master's `IntLayeredOnStyleChange` and
  `IntLayeredChangeEnd` and this branch's `IntCompositionOnLayeredStyleChange`. Leaving out the last one would
  keep a stale `KeepsPicture` on the composition entry.

### Boot hangs: not fixed, and not tied to one image

The earlier note said master `4502bfd4ca9` had fixed the storage boot hang. That was wrong: the clean boots
were luck. On 2026-12-15 the same hang (disk 0:0:0 requests time out, `storport\fdo.c:2273`; NTFS fails on MFT
record 68) hit the CI master image, the local master image, and the candidate image, on some boots and not on
others. The same candidate image booted cleanly one hour and hung the next.

Firmware hangs (no serial output after 180 s) are also frequent: 4 of 5 boots on some runs.

`vmrun.sh` now retries both. A boot with 3 storport timeouts before the launcher finishes counts as a storage
hang; it is killed and retried, and its serial log is kept as `hang-try<N>.log`. Up to 12 tries
(`VMRUN_TRIES`).

### Build break in master: fixed

`hal_apitest` did not compile on amd64 from `1170f8448dc` (missing `dpfilter.h` in
`modules/rostests/apitests/hal/FdtPnp.c`). Master now includes it, and it builds.

## No-activate change (`fix-noactivate-setwindowpos`)

Unchanged since 2026-12-13.

- `user32_apitest NoActivateWindowPos`: Windows 11 91 checks, 0 failures; LiberNT 91 checks, 2 failures
  ("hide above a no-activate window"). Image: CI run 49055533915.
- Likely cause (not verified): the hide path skips `WS_EX_NOACTIVATE` windows in `ActivateOtherWindowMin` and
  `co_WinPosActivatePreviousForeground` in `winpos.c`.
- Before changing them, measure on Windows 11 what happens when the hidden window is a normal one.

## Running the tests on LiberNT (Linux)

The CI images contain no apitests. Put the **stripped** test binaries in `<dir>/bin-<name>/`: take them from
`output-*/modules/rostests/apitests/<name>/`, not from `output-*/symbols/`. The unstripped `symbols/` copies
crashed in `ntdll` during process start (`c0000005`) when run from the payload disk.

    bash vmrun.sh <dir> <LiberNT.img> <name> user32_apitest.exe:LayeredWindowAlpha dwmstack_apitest.exe:layered_flush

To compare several images with the same binaries, use `run-compare.sh <dir>:<img>:<name> ...`. Run both from
bash. In zsh, an unquoted variable that holds the test list is not split into words, so the launcher gets one
wrong test name.

The launcher runs the payload copy of each test first and falls back to `%SystemRoot%\bin`, so an image that
carries its own apitests still runs the binaries you chose.

Results land in `<dir>/res-<name>/`. It needs qemu, KVM, OVMF, `mtools`, `sfdisk` and `mkfs.vfat`. It needs
`sudo` only when `/dev/kvm` is not open to the user. It finds the OVMF files at the Ubuntu or the Arch/Manjaro
path.

Each VM run needs approval.

## Windows machine (WSL `~/LiberNT`)

On 2026-12-16 `~/LiberNT` was moved to `c35a884fe1a` (detached) for the amd64 build. It held an unfinished merge of
master into `3e3e1b17283` from 2026-12-13, which the later merges replaced. It was aborted after saving:

- the staged result: commit `71ba3f647ad`, ref `refs/backup/merge-2026-12-13`;
- the unstaged edits to `dwmstack/CMakeLists.txt` and `testlist.c`: `~/LiberNT-merge-2026-12-13-unstaged.diff`;
- the untracked, older `layered_flush.c`: `~/LiberNT-merge-2026-12-13-layered_flush.c`.

Delete them once they are not needed. The Windows checkout has `LiberNT/LiberNT` as the remote `upstream`.
