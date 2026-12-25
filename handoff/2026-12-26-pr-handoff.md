# Handoff: LiberNT pull request work, 2026-12-26

Notes for continuing this work in a new session. Read `AGENTS.md` at the repository root first.

## Rules that apply

- Commit, push, open or merge a pull request, or post a comment only when the user explicitly asks, and only for that one action.
- Stop only processes started by this work, by PID. Never `pkill qemu`.
- Never run `git stash`, `reset --hard`, `clean`, or checkout/restore on changes that are not ours.
- Commit messages have no AI attribution lines (AGENTS.md). Pull request descriptions end with the "Generated with Claude Code" line.
- Test pull requests and comments: say which build and binary were tested, and state what was not checked.

## Locations

- Build tree: `~/.cache/libernt-pr4136.TOCD`. Its `src` is a git worktree on branch `review-tests` with uncommitted edits (see below).
- Scratch files: `/tmp/claude-1000/s/622898383918/scratchpad`. The file `base` there holds the build tree path.
- VM test images and payloads: `~/.cache/libernt-pr4136.TOCD/vm` (`mkos.sh`, `run4.sh`, `run7.sh`, `boot.sh`).

## Pull request status

| PR | State | Notes |
|---|---|---|
| #4419 timer queue | merged | Ahmed approved the test fix (8e18e56178e). lpi's Windows 11 rerun is requested. |
| #4409 rsaenh | merged | Ahmed approved the test fix (02292b3107e). lpi's Windows 11 rerun is requested. |
| #4401 net start | closed | Ahmed approved at 6d143cd95db, and checks passed. Whether it was merged is not verified. |
| #4400 iexplore | merged | |
| #4229 PEB lock | closed by us | Its fix landed in #4413, as Ahmed noted. |
| #4341 Tiger Lake-H audio | open | Ahmed holds the merge until someone reports real Tiger Lake-H hardware: IDs, the service chosen, and whether sound plays. The reporter may be able to test the MSI GF63 11SC. |
| #3649 theme broadcast | open, changes requested | Branch `theme-mode-broadcast` at 583a0ab6e97. Ahmed found that the test's cleanup deletes the user's theme settings when the helpers fail to start, and asks that the receiver window be checked before it is closed. The fix is in the working tree, not committed. |
| #4397 (issue) | open | Dapodik install and Apache. No reply yet. |
| #2301, #3650, #4136, #4137, #4176, #4204, #4223, #4421 | open | No new review found on 2026-12-26. |

## #3649 fix (uncommitted, in the `review-tests` worktree)

- `modules/rostests/apitests/lnttheme/scheme.c`: the test saves the `Software\LiberNT\Theme` values and the light/dark mode values before it changes anything. If the save fails, it skips and changes nothing. Afterwards it restores them exactly. It no longer calls `LntThemeClearSelection`. It also checks that the receiver window belongs to the receiver process.
- Test binary: `vm/t23/th-fix.exe` (64-bit).
- Results: with the saved theme name present, the fixed test restores the settings exactly. The old test leaves its applied values behind (`vm/res-tc`). Plain runs pass: `lntscheme` 26/0, `lntbroadcast` 58/0 and `lntreload` 13/0, three runs each.
- Still open: the case where the saved theme name is missing and the user has their own values. Ahmed's point is that the old test deletes them. Payload: `vm/t25/t.cmd`. Its disk `vm/os-tn.raw` was created by an interrupted command, and its contents were not verified. Run it with `sh run7.sh tn t25/t.cmd t25/th-fix.exe t25/th-old.exe`.
- Analyzers: clang-tidy and cppcheck report only the known false positive on `switch` without `default`.
- Next, once the missing-name case passes: commit the change to `theme-mode-broadcast` (with the index method, not checkout) and push only if the user asks.

## Dapodik VM

- The install finished with exit code 0 at 20:34 VM time. `DapodikDB` runs.
- `DapodikWebSrv` failed with error 1053 (30-second limit). Apache started by hand listens on port 5774, and the Dapodik login page opens.
- Not checked: whether both databases exist with their data. The disk is locked while the VM runs, so it must be stopped first. The VM is still running (`vm/all.pid`, PID 135527). Stop it only with the user's approval.
- Open lead: 91 heap warnings from `ioncube_loader_win_7.2.dll` in `vm/all.serial`.
- The old install watcher has ended.

## Other leads

- `net stop` does not wait for the service to stop.
- Apache as a service misses the 30-second start limit on this slow VM.
- LiberNT gives 32-bit programs the `(x86)` App Paths folder, unlike Windows.

## Next steps, in order

1. Run the missing-name case for #3649 and report it to the user.
2. Ask the user whether to commit and push the #3649 fix, and whether to reply to Ahmed.
3. Ask whether to stop the Dapodik VM so the databases can be checked.
4. Ask lpi for the Windows 11 reruns on #4409, #4419 and #4401.
