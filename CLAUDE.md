@AGENTS.md

## Building and testing on this machine

Local notes, verified on 2026-12-12.

- Windows 11 has no compiler or build tools. Build in WSL `Ubuntu`, in the separate checkout `~/LiberNT` with `output-Clang-amd64-debug` (4 CPUs, 6 GB RAM, KVM).
- Edits made in the Windows checkout do not reach `~/LiberNT` by themselves. Copy the changed files with CRLF stripped, or fetch the branch there.
- Compile check: `CCACHE_DISABLE=1 ninja -C output-Clang-amd64-debug win32k user32_apitest`.
- The disk image target is `liberntimg`. `image` only builds a small test DLL. A build without Mesa/LLVM objects takes hours.
- Keep the `wsl.exe` process running for a long build, as a background task. A `nohup` build left behind in WSL stopped when the distribution shut down.
- `pkill -f ninja` inside `bash -lc` also kills that shell. Use `pkill -x ninja`.
- `scripts/vm_monitor.py` forwards to `~/reactos-scripts/vm_monitor.py`, which is not on this machine. `cppcheck` is not installed either.
- Windows 11 baseline: copy `user32_apitest.exe` out of WSL and run it natively with the test name. `NoActivateWindowPos` skips when it cannot take the foreground; rerun it while the desktop is idle.
- GitHub Actions is enabled on the `sabaoongfx/LiberNT` fork (checked 2026-12-13). A `workflow_dispatch` run of `build.yml` only seeds ccache and uploads no image.
