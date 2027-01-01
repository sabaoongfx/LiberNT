# Browser plan from Firefox and Ladybird, 2026-12-26

What two real engines do that ours does not, what it costs us, and what to do about it, in order.

Read at: Ladybird `df98d2c7`, Firefox `59150734`, our branch `browser-step3-observers` `9795d66159a` plus the
`window.onerror` change, committed since. The clones are in WSL, `~/browser-research` (latest revision only; Firefox has only
the engine folders).

## The main finding

Firefox and Ladybird keep one live page and update the part that changed. We rebuild the page.

| Step | Firefox | Ladybird | Ours |
|---|---|---|---|
| A script changes the page | Marks what is dirty (`PresShell::FrameNeedsReflow`) | Records the level: repaint, relayout or rebuild (`StyleInvalidation.h`) | `__lntSerialize` writes the whole DOM as HTML text, litehtml parses it again |
| Which styles to redo | Map from class/id/attribute to the selectors using it (`invalidation_map.rs`) | The same (`pipeline/invalidation.rs`) | All of them |
| Which layout to redo | Up to the nearest reflow root | Up to the nearest relayout boundary (`partial_relayout.rs`) | All of it |
| Script reads a size | Finishes only pending work | The same; reuses sizes that still hold | After a change: write, parse, style and lay out everything |
| Scrolling | Separate from the page's thread (APZ) | In the compositor process | Moves the pixels, no layout (`ScrollTo`), but in the window's thread |

### Measured

Synthetic page, one word changed, `-O2`, Linux host, fixed-width test font, median of 5. Real pages on LiberNT will
differ, since text is measured with GDI there.

| Elements (about) | Check | Write HTML | Parse + style | Layout | Total |
|---|---|---|---|---|---|
| 500 | 3 ms | 19 ms | 21 ms | 4 ms | 47 ms |
| 2000 | 9 ms | 75 ms | 51 ms | 16 ms | 151 ms |
| 5000 | 22 ms | 203 ms | 113 ms | 38 ms | 376 ms |

The same change made inside the live litehtml document (`append_children_from_string`, median of 7): 6, 31 and 74 ms.

### Measured on real pages

LiberNT amd64 debug build (litehtml and QuickJS at `-O2`, our own C++ at `-O0`) in a KVM VM with 4 CPUs, home pages
loaded once per run, about 25 to 50 s recorded. GitHub had not finished at 50 s. Runs vary by up to about 40%.

| | DuckDuckGo (3 runs) | GitHub (2 runs) |
|---|---|---|
| Forced rebuilds (script reads a size) | 3 to 4, 1.7 to 2.8 s | 5, about 23 s |
| Written again, found unchanged | 2 to 3, 0.4 to 1.6 s | 0 |
| Redraws | 15 to 16, 7 to 10 s | 1, 3.4 to 3.7 s |
| One document build | about 0.4 s | about 3.4 s |
| Longest script task | 7.0 to 10.0 s, no forced rebuild | 18.6 to 19.5 s, about 13 s of it 3 forced rebuilds |

- The guess that forced layouts cause DuckDuckGo's 5 to 10 s tasks was wrong. Stack samples (1 run) put 5.3 of 10.0 s and
  2.3 of 3.1 s in linkedom's `matches()`. At least 2.3 and 0.7 s ran below the animation check; most stacks were cut at
  12 lines, so its full share is not known.
- For GitHub the guess was right. Of 21.9 s of style work in 7 builds, 11.7 s was parsing style sheets and 7.8 s matching
  them to elements.

## Can we use their code?

- Ladybird (BSD-2-Clause) could be reused with its notice, but the engine is about 1.85 million lines of Rust and 0.28
  million of C++, and needs Skia, ICU, FFmpeg, OpenSSL and Qt. Not realistic inside `lntweb`.
- Firefox (mostly MPL-2.0) is tied to its own XPCOM, build system and Rust style engine. Study it, do not copy it.
- So: keep litehtml and QuickJS, and take over the design.

## Steps

Each step: failing test first, own commit, measured before and after.

1. **Dropped: layout on every scroll step.** An earlier version of this plan said that scrolling lays out the page again.
   That was a misreading: `ScrollTo` only moves the pixels.
   Lead to check instead: `ScrollTo` moves the whole window content and redraws only the uncovered strip, so an element
   with `position: fixed` may move along with the page until it is redrawn. Not reproduced yet.
2. **Done 2026-12-26: count the forced layouts.** Results below. It led to two steps that came before step 3, both done:
   - 2a. **Done, `09d33a5c358`: selectors are compiled once.** DuckDuckGo's longest script task went from 7 to 10 s to
     about 3.3 s (2 runs). linkedom's compiled selectors store match results, so they are kept with that switched off.
   - 2b. **Done, `a324483daa4`: unchanged style sheets are parsed once.** One GitHub build went from about 3.4 s to 1.5 s.
     Found on the way and fixed: `<style media=print>` applied on the screen (`7d16bce6337`).
3. **Done 2026-12-26, in another form than planned: send changes instead of the page.** The page is still built again from
   text after a change, but the expensive parts of that are kept:
   - `75e0b218f8d`: a page built to measure it is also the one that is drawn.
   - `6d05ad6f4cc` (3a and 4): which rules match an element is remembered between two builds.
   - `4e672a6c7d5` (3b): only changed parts are written as HTML. GitHub 285 to 26 ms, Wikipedia 194 to 11 ms.
   - Found on the way and fixed: generated boxes made generated boxes without end (`f3168c3debf`).
   Not done: changing the live litehtml document in place.
4. **Done with 3a.** There is no map from class, id and attribute to selectors as in both engines.
5. **Done, `71169f74f50`: show the page earlier.** First drawing in the VM: GitHub 12.5 s (1 run) to 6.2 to 7.4 s (5 runs),
   DuckDuckGo 1.8 to about 0.9 s, Wikipedia 11.3 to between 8.0 and 10.6 s. Open: an `async` script still runs in its turn.
   - Found on the way and fixed: scripts measured the page at a wrong width (`f48bc22eeb0`).
6. **Replaced by something smaller, `9d77523b8ed`: a page is laid out once instead of twice.** The layout step of the window
   went from 680 to about 35 ms on GitHub. Real partial layout is not implemented: it is a large change in litehtml, and
   building the page (about 1 s on GitHub, 1.8 s on Wikipedia) now costs far more than laying it out (about 0.2 s).
7. **Done, `85470cb58d7`: repaint only what changed.** DuckDuckGo's median painting went from about 50 to 10 ms. Wikipedia
   gains little, since its changes reach most of the window. Every partial painting of the three pages was equal to a whole one.
   Open: a letter that reaches more than its height beyond its line may not be drawn again as a whole.
   - Found on the way and fixed: `window.onclick`, `window.onkeydown` and others never ran (`01eade82900`).

**Added 2026-12-26 (evening), 6 more local commits, not pushed:**

- `11876176488`: the crash on GitHub. It was not in the browser: `LB_GETTEXT` and `CB_GETLBTEXT` of a row with 1024 characters
  or more overwrote the stack (win32k) or the heap (user32). The console window of the browser reads its rows that way, so a
  page that logs a long line could crash it. An image without this commit still crashes; `~/claudetest2/caret.img` is one,
  `~/.cache/lntsync/sysimg/fixed.img` in WSL has the fix.
- `35815944246`: letters that reach far beyond their line are repainted as a whole (open point of step 7).
- `6676e2daf6b`: `async` scripts no longer hold up the page (open point of step 5).
- `d7a446ea4c0`: errors of `customElements.define()`.
- `ef3f28219e6`: `document.baseURI` no longer searches the page each time.
- `f614f8e46ff`: the page is changed in place instead of built again (open point of step 3). On GitHub 35 of 41 builds.
- GitHub's hero text, blank before, now appears, but only about a minute after the page is opened, because of its scripts.

**Added 2026-12-27, 5 more local commits, not pushed:**

- `aaa20c0f096`: computed styles look up rules by id, class, attribute and tag. Reading 250 values on the saved GitHub page:
  22 to 1.7 s the first time, 0.3 to 0.5 s after that (Linux host).
- `713ac520b6d`: `getComputedStyle()` sees rules added with `insertRule()`.
- `e2cbaab562d`: `:is(.a, [b])` and similar selectors were cut in two at the comma.
- `5bc20fba99e`: boxes inside CSS columns could be moved twice.
- `bd404d986a3`: nested boxes are not laid out again for sizes that change nothing. GitHub: 65 to 32 ms per layout (host).
- GitHub's header text in the VM (1 run each): about 65 s before, 38 to 46 s after the styles, 30 to 38 s after the layout.
- All 63 partial paintings on GitHub, DuckDuckGo and Wikipedia were equal to whole ones.

**Partial layout is put off.** The last commit took much of its gain. In the VM an update of GitHub now takes about 180 ms, 77 of
them layout. Keeping the boxes of unchanged elements would save an estimated 3 s of the first 60 at best, and it is a risky
change: boxes with absolutely positioned content, tables and counters would have to be left out.

**Full builds of GitHub, 2026-12-27, 2 more local commits (27 in all, not pushed):**

- Causes: a script adds a style sheet of 1154 bytes and changes its link later, a script adds a `<style>`, and scripts set
  `data-turbo-loaded` and `aria-describedby` on `<html>`. Most of it happened for both copies of the page.
- `6332dba7211`: added style sheets are parsed alone, and only the elements they match are created again. Removed sheets and new
  ones with `@layer`, `@import`, `@font-face` or `::selection` still lead to a full build.
- `d5ccc5b6f18`: `data-` and `aria-` attributes of `<html>` that no selector mentions are taken over.
- GitHub in the VM: 6 full builds before (9 in another run), 2 now, both at the start. 49 changes were made in place.
- The header text still appears between 30 and 38 s (1 run each), so the time before it is spent elsewhere.

**Where GitHub's first 35 s go (measured 2026-12-27, one run in the VM, from the arrival of the page to the visible headline):**

| Part | Time | Share |
|---|---|---|
| Building the page and changing it (33 times) | 17.8 s | 50% |
| GitHub's scripts and events | 9.4 s | 27% |
| Writing the page as text (about 0.1 s each time) | 3.2 s | 9% |
| Waiting for script files | 3.0 s | 8% |
| Everything else | 2.1 s | 6% |

- The first build takes 4.5 s: 1.8 s of it are 21 style sheets that are downloaded one after the other.
- The second full build takes 2.5 s. One inline style sheet is different by then, so all 2.4 MB of styles are parsed again.
- 55 imported script files are also loaded one after the other, about 55 ms each.
- One event handler changes the page and reads the layout 12 times in turn: 4.2 s.
- LiberNT's memory allocation in this debug build (ntdll is built with `-O0`) takes about 200 ns for a small block and 600 ns with
  random sizes, on the host 12 and 70 to 180 ns. Plain computing is as fast as on the host. The first build makes 4.1 million
  allocations (1.1 GB in all), a change in place 77,000.

**Files are downloaded at the same time, 2026-12-27, 6 more local commits (33 in all, not pushed):**

- `0b9d88bb2ed`: one queue for each page (`aheadqueue.h`) with 6 loaders in all: style sheets, then scripts, then `modulepreload`
  links. A file that is needed now leaves the queue and is loaded at once.
- `f1cd1ca2374`: the imports of a module and `import()` calls go into the queue before the first one blocks (new QuickJS hook).
- `b3b4e97a7b2`: the same for the style sheets of pages without scripts (new litehtml hook).
- GitHub's headline in the VM, 3 runs each in turn: 33.7 to 34.9 s before, 30.0 to 30.8 s after. The page waits for script files
  0.2 s instead of 3.0 s. Building the page still takes 16 to 17 s, scripts and events about 9 s.
- Found on the way and fixed: links without an address loaded the page itself as a style sheet (`e7dd8b6933b`), the layout and
  the scripts had different addresses for `../a.css` (`f552259b927`, `webaddress.h`), and a page that was left wrote
  "interrupted" to the console of the next one (`d6cd3d1b1f5`).
- International host names still take the old way in `webaddress.h`.

**The rules of each style sheet are kept, 2026-12-27, 4 more local commits (37 in all, not pushed):**

- `1b2c2c1e3f7`: a style sheet with cascade layers that a page links several times is parsed once. GitHub links one of 839 KB four times.
- `6bbc36c85cc`: a full build parses only the sheets that the last page did not have (27 ms instead of about 1.7 s in the second
  build of GitHub). If a sheet with `@layer` or `@import` comes or goes, all are parsed again.
- Found on the way and fixed, compared with Edge 159: generated content and counters came from styles that were not final
  (`fa7e3336bd4`: counters went 2, 4, 6, `content: var()` showed nothing), and the rules of `::before` and `::after` were applied to
  the box instead of its element (`8dc3e34e1db`: `*::before` made no box, boxes from `:hover` or a media query never appeared).
- GitHub's headline in the VM, 3 runs each: 29.7, 30.2 and 36.1 s before, 22.9 to 26.3 s after. Building and changing the page takes
  10.4 to 11.9 s instead of 16.1 to 20.4 s. The run with 36.1 s was made earlier than the others, not in turn with them.
- The finished pages of GitHub and Wikipedia are equal to the old ones pixel for pixel. DuckDuckGo differs in 42 pixels of
  the taskbar clock (3:10 and 3:11).
- There is a third full build at about 17.5 s, which reuses all rules. Its cause is not known yet.
- Every change copies the text of all style sheets (5.2 MB on GitHub) only to compare it. Fixed in `e5511ce2773`, see step 3.
- `TestLiveDocument` takes 117 of the 218 s of the layout host test, which is built without optimization.

**Step 3, 2026-12-27 night: fewer allocations while style sheets are parsed. Smaller than estimated.**

- Counted on the host, with the render2png converter linked against the current litehtml and a counting `operator new` that
  keys each allocation by its first three litehtml functions. One load of GitHub's page: 4.11 million allocations, 1.18 GB.
  3.14 million of them (76%) come from the style sheet parser and its token copies, the rest from styles, layout and paint.
- The VM's allocator costs about 200 ns per call. Even removing every allocation of the parser would save about 0.6 s over the
  whole page, not 2 s.
- `87418b7e7ac`: each declaration reserves room for 8 tokens. 221,021 fewer allocations (3,889,153 instead of 4,110,174), the same
  output. Bytes rise by 2.5 MB, freed after each declaration.
- Not done, and the larger part: the tokens of a declaration are copied through the style API. `style::add` and
  `parse_style_rule` take them by `const&` (about 230k copies), `add_property` copies the whole list into each longhand of a
  `var()` shorthand, and `parse_comma_separated_list` copies its list. Each is 5 to 7% of the parser's allocations. Removing
  them means moving tokens through the style API, a larger change.
- `e5511ce2773`: a change no longer copies the text of all style sheets (5.2 MB on GitHub) only to compare them. Not measured in
  the VM: the copy is a few milliseconds per change at most, which the VM's noise (about 2 s between runs) cannot show.
- Checked with `e5511ce2773`: builds for amd64, i386 and arm64. In the VM (amd64), the mshtml suite passes: 106 suites, 3418 checks,
  0 failures. GitHub loads with no script errors, and its screenshot differs from the previous build only in the taskbar clock.

**Step 4, 2026-12-28: the first piece, `5deeea990b6`: a write asks for frames only when one was added.**

- Measured on the host with the GitHub page (367 KB) in the engine. A write with no change took 8 ms and a change with its write
  about 7 ms, the change itself 0.2 ms. Each change rewrites about 50 to 60 elements, the ancestors that are over the 32 KB part
  limit. Timing the pieces of a write: the query for `iframe,frame` over the whole page, run on every write, took 4.25 ms, and
  `writeParts` 3.75 ms. Nothing else mattered.
- `5deeea990b6`: the render observer sets a flag when a frame is added, or a subtree that holds one. A write queries the frames
  only then. Host: a write with no change 6.0 to 1.2 ms, a change with its write 6.2 to 1.6 ms. The written page is byte-identical
  after five changes.
- Tried and dropped: building each element's content in an array and joining it once instead of `+=`. Slower, 250 ms against
  168 ms for 20 writes, so the copying is not the cost.
- Tests: `lntweb.script` gained `TestFramesOfPage` and `TestNewFrames`, with a native that counts frame windows. A mutant that does
  not set the flag from records is caught. A mutant that checks the flag before taking the pending records is caught, and it also
  breaks `TestPageParts` (stale parts), so the order is needed. A mutant without the initial flag is not caught: the render watch
  is created by the first window lookup, which the test page has already made before its script adds a frame. The initial flag
  stays as the safe default for a watch made after a frame was added.
- VM, amd64: the mshtml suite passes, 106 suites, 3418 checks, 0 failures. One boot stalled and the script retried it. Not timed in
  the VM.
- Still open in step 4: the litehtml side. `update: parse text` parses the whole page every change (about 40 ms in the VM), and the
  write is still whole-page in its ancestors. The larger gain is an update of the changed subtree only, which needs the script side
  to name the element that changed. Not started.

Next, in this order (savings are estimates):

1. Done, see above.
2. Done, see above.
3. Partly done, see below: fewer allocations while style sheets are parsed. The 2 s first estimated was too high.
4. Partly done, see step 4 above: the frame query is gone. Still open: the whole-page parse of each change in litehtml and the
   whole-page write. Largest gain, largest change.
5. `update: check rules` for the second copy of the page, and partial layout, only if they matter again after that.

Not worth it: property inline caches in QuickJS-ng (removed upstream, a later attempt showed no gain).

Later:

- **Separate process for pages.** Both engines run pages in sandboxed processes. Ours parses untrusted HTML, fonts and
  pictures inside the browser process, so one crash ends every page and one exploit gets the user's rights.
- **Timer budget.** Firefox slows down pages that use too much time in timers (`TimeoutManager`).
- **One DOM.** Both engines have one C++ DOM that scripts wrap. We keep one in JavaScript (linkedom) and one in litehtml.
  Replacing linkedom is a rewrite; step 3 gets much of the gain without it.

Bugs from `BROWSER.md` and the `onerror` work stay separate: the blank GitHub header, handlers set with
`body.setAttribute`, and errors in custom element callbacks.

cppcheck: the command in `AGENTS.md` stops at the C++ runtime headers for `lntweb` and litehtml and checks nothing. Leave the
runtime's include path out and use `--library=std,windows`.
