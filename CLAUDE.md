@AGENTS.md

## Building and testing on the Windows 11 machine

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

## Building and testing on the Linux machine (Manjaro)

Local notes, verified on 2026-12-14.

- Checkout `~/Documents/code/libernt`, with build directories `output-Clang-{amd64,i386,arm64,riscv64}-debug` and `output-GCC-i386-debug`. 4 CPUs.
- Image: `ninja -k 0 -C output-Clang-amd64-debug liberntimg user32_apitest dwmstack_apitest`. A full build from a cold tree took about 2 hours; after a large master merge, about 15 minutes. Check ninja's own exit code, not the exit code of a pipe.
- `hal_apitest` breaks the image build on current master (see HANDOFF.md); add the `dpfilter.h` include to `FdtPnp.c` for the build, and remove it afterwards.
- Do not switch branches or merge in the build checkout while a build runs. Use `git worktree add` for other branches.
- VM runs: `CITEST=<dir> bash vmrun.sh ...`. `/dev/kvm` is open to the user, so no `sudo`. OVMF is in `/usr/share/edk2/x64/`. Native QEMU did not crash; slow firmware starts were cut off as hangs with the old 90-second wait.
