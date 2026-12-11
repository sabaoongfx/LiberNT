# P9 Windows 11 run: notes for whoever runs it (including Claude on Windows)

Written 2026-12-12 on the Linux side, for the Windows 11 run of the rewritten
P9 tests. Read all of this before running anything.

## What this is

LiberNT pull request #2273 ("Keep Firefox fullscreen") got a review asking for
changes (review 6307278784, @lpi). Summary of the review:

1. `winpos.c`: the `WS_EX_NOACTIVATE` early return in `co_WinPosActivateEntry`
   changes both the same-thread and the other-thread case. Keep what Windows
   does, and pin **both** cases in the test.
2. `window.c`: when an already visible window becomes layered, keep the pixels
   Windows keeps.
3. Frame change: test that the existing client content moves to its new origin
   and that **only** the exposed strips are invalidated.
4. The tests waited fixed times (`PumpFor`). Synchronize on the event or the
   completed paint instead, then rerun the final test binaries on **Windows 11**,
   **unfixed LiberNT** and the **patched build**.
5. Split the three fixes into separate PRs.

Done so far on Linux:

- The PR is split into three local branches off `master`:
  `fix-p9-framechange`, `fix-p9-noactivate`, `fix-p9-layered`. Those branches
  are not pushed yet.
- The three tests are rewritten with no fixed waits:
  - `FrameChangeUpdateRegion` uses `UpdateWindow`, which returns after
    `WM_PAINT`, and reads pixels from the window DC.
  - `NoActivateWindowPos` waits on the helper thread's event, then drains the
    message queue.
  - `LayeredNoAttributes` uses `UpdateWindow`, a queue drain and `DwmFlush`,
    and reads screen pixels.
- This branch, `p9-win11-run`, merges the three branches. It adds this folder
  with a prebuilt `p9_apitest.exe` (x64) that holds only the three tests.
  Nothing else in the tree changes for the run.

This run is step 4, the **Windows 11** part. Its purpose is to find out whether
the new test expectations match real Windows 11. LiberNT runs come later, each
one approved separately.

## How to run

1. Use a normal local desktop session on Windows 11 x64, not RDP. Leave display
   scaling as it is, but write down the scaling percentage.
2. Close or minimize anything that could pop up on top: notifications, update
   dialogs.
3. Double-click `run-p9.bat`, or run it from `cmd` in this folder. It runs each
   test 3 times, about 10–30 seconds in all. Windows flash on screen. **Do not
   touch the mouse or keyboard** while it runs: focus changes break the
   foreground checks.
4. The results go to `results\`: `frame_N.txt`, `layer_N.txt`, `noact_N.txt`
   and `winver.txt`.

The program only creates, moves and destroys its own windows and reads pixels.
It changes no settings and needs no admin rights.

## What each check expects (and how sure that expectation is)

`ok` lines that fail print as `Test failed: ...`. Each file ends with
`N tests executed (0 marked as todo, F failures), S skipped.`

### FrameChangeUpdateRegion (about 20 checks)

A topmost `WS_OVERLAPPEDWINDOW` 400x300 window at 100,100 paints a red mark at
client 8,8–48,48 and a blue mark at client 300,200–340,240. The test then
changes the style to `WS_POPUP` and calls `SetWindowPos(0,0,600,450,
SWP_FRAMECHANGED)`. Before any `WM_PAINT` it checks:

- the update region equals exactly (0,0,600,450) minus (0,0,old client size).
  On a mismatch it prints `trace` lines with every update rectangle. **Copy
  those lines into the report.**
- the kept client centre and corner are not in the update region, and the
  right strip, the bottom strip and the corner 590,440 are;
- both marks are still at the same **client** coordinates, read from the
  window DC (content moved with the client origin);
- no `WM_PAINT` happened during `SetWindowPos`.

Confidence: an earlier Windows 11 run showed the strips invalidated and noted
that the old bits are kept at the new client origin. The **exact-region** and
**mark-pixel** checks are new and not yet observed.

### LayeredNoAttributes (about 12 checks; skips if the screen cannot be read)

- A layered window that was never given attributes is shown: it must **not**
  be drawn (white background pixel). This was observed on Windows 11 before.
- `SetLayeredWindowAttributes(alpha 255)` draws it black. Observed before.
- **New:** a visible, painted black window gets `WS_EX_LAYERED` with no
  attributes. It must **stay black**, and `GetLayeredWindowAttributes` must
  fail. The earlier Windows 11 run showed that it stays drawn, which is why the
  old opposite check was removed.
- After `WS_EX_LAYERED` is removed again it is black. Observed before.

### NoActivateWindowPos (about 26 checks; skips if it cannot take the foreground)

A helper window is created with no style. It is given `WS_EX_NOACTIVATE`
(plus layered/transparent/fullscreen in one variant), then gets
`SetWindowPos(HWND_TOPMOST, ...)` **without** `SWP_NOACTIVATE`. It stays
hidden. The main window starts out foreground and active.

- **Other thread** (2 variants): the main window stays foreground and active,
  with no deactivation messages. Observed on Windows 11 before.
- **Same thread** (2 variants), **new and least certain**: the test expects
  the **helper** to become foreground **and** active, and the main window to
  get a deactivation. The earlier Windows 11 run showed only that the main
  window *lost* foreground and activation. It did not record which window got
  them. If these checks fail, the failure message prints the actual
  foreground/active HWND and the helper HWND. **Record exactly what they were**
  (helper, NULL, or some other window). That decides what the test must pin.

## What to do with the results

- **Do not change the tests or the expectations on the Windows side** to make
  them pass. Record what Windows does. The Linux side updates the tests from
  that.
- Report, per test and per round: the summary line, and every `Test failed`,
  `skipped` and `trace` line verbatim. Say whether the 3 rounds agree. A check
  that fails only sometimes is a synchronization problem, not a Windows
  behaviour, and needs to be called out.
- Also record: the Windows build (`results\winver.txt`), display scaling, and
  whether this is a VM or real hardware.
- Commit the `results\` folder to this branch (`p9-win11-run`) and push it to
  the **fork** remote (`https://github.com/sabaoongfx/LiberNT.git`) only.
  **Never push to `LiberNT/LiberNT` (upstream).** Then the Linux side can pull
  it. Suggested commit message: `[P9] Windows 11 results for the rewritten
  tests`.

## Ground rules (from the project plan)

- Everything here is written from observed behaviour. Do not consult or quote
  any proprietary source when interpreting results.
- Upstream is not changed. Nothing goes to the upstream project without
  explicit approval.

## How the exe was built (for reference)

On Linux, from this branch's sources. `build.sh` compiles the three test files
plus `testlist.c` (only these three tests). It uses the compile flags, CRT
startup and import libraries from `output-Clang-amd64-debug`, then links them.
The exe imports only standard gdi32, user32, kernel32 and msvcrt functions. It
compiles cleanly with `-Werror` under Clang amd64 and GCC i386, and under Wine
it lists its three tests. It has not run on Windows or LiberNT yet.

Branch heads at build time:

- `fix-p9-framechange` 1e8103a15e4
- `fix-p9-noactivate` 7f6c2e426b5
- `fix-p9-layered` ad447be58c2
