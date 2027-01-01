# Browser handoff, 2026-12-25

Simple Web Browser: `base/applications/iexplore` (window) and `dll/win32/lntweb` (page engine).
Code: branch `browser-litehtml-update` on this fork, 35 commits on master `6c8d0725257`, last one `bd942846a46`.
There is no PR yet. Scripts named below are in `browser/` on this branch.

## Done last (2026-12-25)

| Commit | What changed |
|---|---|
| `92245ce744e` | Logins are not saved in the recent list or bookmarks, searches on any site are not listed, Rename/Remove hit the bookmark that was clicked |
| `5b23f668e79` | Bookmarks are read again only after a change; field colors in one place; comments removed |
| `1d5ec7f78ae` | Scripts find elements by their id at the moment of use; `window.name` |
| `3cef3a81e9f` | Inline `on...` handlers and `javascript:` links work without a script element |
| `381d84f9de5` | Focus events for boxes, check boxes and lists; `FocusEvent` |
| `bd942846a46` | Typed text in the address bar stays while a page loads |

Checked:

- Host tests `iexplore.*`, `lntweb.script`, `lntweb.pagescripts` pass. mshtml suite on amd64 in the VM, run at
  `381d84f9de5`: 3293 checks, 0 failures.
- `DocumentFieldFocus` passes on Windows 11 (17 checks, 3 runs); unfixed LiberNT failed 4 of them.
- i386 and arm64 build; they were not run. cppcheck: only known false positives.
- The bookmark menu and address bar fixes have no automated test, only checks by hand in the VM.
- A page titled `CON` saves its bookmark on LiberNT, as on Windows 11.
- Starting scripts for inline handlers costs about 0.05 s on a small page and 0.9 s with 1500 paragraphs.

## The freeze (measured, nothing changed yet)

DuckDuckGo home page, time that blocks the window:

| Work | Time |
|---|---|
| Page timers (`setTimeout`) | 25.8 s in 17 calls, longest 10.4 s |
| Page scrolling itself (`WM_LNTWEB_SCROLL`), mostly loading fonts | 2.5 s |
| Layout and painting | about 0.2 s |

- Cause: `Script::FireTimers` (`script.cpp`) posts `WM_LNTWEB_TIMER`; `ViewProc` (`view.cpp`) then waits in
  `EvaluateScript` until the script thread is done. This came with the MSHTML document (`4eabac2fae8`). The same
  function already calls `__lntFire` directly when the message cannot be posted.
- Compiler optimization is not the answer: litehtml, quickjs, lunasvg and plutovg are already built with `-O2`, and
  a copy with the rest at `-O2` too was as slow (29.0 s in 36 calls).
- To measure again: `timers.py` adds the timers to a scratch copy, `ms1.py` opens the page and prints them.

## Next, in this order (proposed, not confirmed yet)

1. Run the timers of browser pages (`Info.Browser`) on the script thread, without the window. Keep the detour for the
   MSHTML document. Look at `MessageGate::Sent` and give each timer its own `Task.Start`. Failing test first.
2. Find out why one timer takes 5 to 10 s.
3. Load fonts without blocking the window (`Container::LoadInlineFontFaces`, 2.2 s the first time).

Then, from the approved plan:

4. Drop-down lists stay white on dark pages: the closed list first, then the opened one.
5. QuickJS 0.18.0 to 0.19.0. Local changes to reapply: `17a2fe2d463`, `922b2c66436`, `quickjs_libernt.h`.

Known gaps: `input.focus()` from a script does not move the real focus; elements sharing a name are not a collection;
the DuckDuckGo search button sits in the wrong place; iframes are blank; no canvas, WebSocket or workers.
Google shows its simple page or a robot check: do not work around it.

## Rules that are easy to miss

- Read `AGENTS.md` on the browser branch, it is newer than the one on older branches: failing test first, one commit
  per bug, no comments, cppcheck before a commit, no `Co-Authored-By` from an AI tool.
- 13 older commits of the branch (up to `c4b7e7a13eb`) still carry `Co-Authored-By`. Decide before a PR.
- No PR and no push without asking. Commit with the GitHub noreply address.
- UI choices: no blue toolbar, no search bar shadow, no "active" styling, centered search, Google as default with the
  Google/DuckDuckGo list on the left, delete X per site on hover.
- Test in the visible VM window, do not use cmd in it. Never boot "Debugging" in a VM with network.

## Setting up on Linux

1. `git fetch origin && git switch browser-simple-web-browser` (PR #5261; the release-build work is on this branch)
2. Build amd64: `CCACHE_DISABLE=1 ninja -C output-Clang-amd64-debug lntweb iexplore mshtml_apitest`; the disk image
   target is `liberntimg`.
3. Host tests: configure `submodules/host-tests` in a folder outside the tree, then
   `ctest -R '^(lntweb|iexplore)'`.

The scripts were written for WSL. They expect the source in `~/LiberNT-claude`, host tests in `~/hosttests-browser`
and the VM files in `~/claudetest` and `~/claudetest2`, and copy from `/mnt/c/...`: change those paths first. The VM
images are not in git; make a new system image with `liberntimg`.

| Script | Use |
|---|---|
| `livec.sh` | Visible VM with internet that starts the browser |
| `dep3.sh` | Copy the new `lntweb.dll` and `iexplore.exe` to the VM payload |
| `dd.sh`, `lt.sh`, `rs.sh` | Host tests of iexplore, layout and scripts |
| `lw.sh`, `mb2.sh` | Build `lntweb`, build `mshtml_apitest` |
| `mri.sh` + `su.sh`, `mrf.sh` | Whole mshtml suite in the VM, one test |
| `act2.py`, `key.py`, `sheet.py` | Mouse and screenshots, keys, montage of screenshots |
| `slow.py`, `late.py` | Local test servers |
| `timers.py`, `ms1.py`, `tm.py` | Timers for the freeze, print them, time until a page shows |

## Session of 2027-01-01 (PR #5261, github.com rendering)

- PR #5261 (`browser-simple-web-browser`) is at `e39fccf4730` on the fork. It adds one line to
  `dll/win32/lntweb/view.cpp`: the branch's litehtml bump changed `get_element_by_point` to seven
  arguments, and line 529 still used five, so the branch did not compile. The fix passes `X, Y` as the document
  point, as master's call does. No pinning test yet: the file is Windows-only and the host tests do not build it.
  The plan is a compile-level check of `view.cpp` before and after the fix, run in the release build.
- The debug image has no `lntweb.dll` on purpose: `ENABLE_LNTWEB` is on only for the Clang release CI build.
  The serial log shows `LoadLibraryExW(lntweb.dll)` failing with `c0000135`. The earlier "debug build" comparison
  was against the plain-text fallback, not the engine.
- The release ISO artifact from master `aa5ae81` (`LiberNT-release.iso`, kept in scratchpad) renders Google with
  its styles. github.com fetches (416 KB) and the title changes, but the body keeps the Google page, also after F5.
  Unconfirmed cause: `LoadView` in `view.cpp` takes the `StartScript` path for pages with scripts, and the new
  document never lays out. No repro test exists yet. Next: log the stages of `LoadView` and `StartScript`
  in the release build, then write the failing test for the stage that stops.
- Build: worktree `~/LiberNT-lntweb` (WSL, detached at `8bfe44e8733` plus the fix), `output-Clang-amd64-release`,
  configured with the CI release flags and `-DENABLE_LNTWEB=ON`. `ninja -j4` ran out of memory on the 6 GB
  machine, so use `-j2`. Then it hung in a nested CMake reconfigure of `_wow64_i386`; it was stopped by hand before
  the reboot. Restart with `ninja -j2 liberntimg` in that folder.
- `~/LiberNT` in WSL has someone else's uncommitted edits to `base/applications/network/net/cmdStart.c` and
  `modules/rostests/apitests/net/NetStartCommand.c`. They were left alone. Do not reset that checkout.
