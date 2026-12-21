# Contour keeps an old shell after a profile edit

This supports the bug report **Editing a separate profile leaves new daemon sessions using its old shell**.
A running daemon on Contour 0.9.0 master started Fish after the default profile file switched to Bash.
Changing the modification time of `contour.yml` made the next session start Bash.

## Reproduce the missed reload

Use Linux with GNU Make, curl, tar, sha256sum and a C++23 compiler.
Run from the root of a fresh checkout.

```sh
# Run from the directory containing Makefile.
make build CXX=g++-14
./probe fixture | tee result.txt
grep --fixed-strings --line-regexp 'After profile edit: shell: /bin/bash' result.txt
```

The build checks the SHA-256 of the pinned Contour archive before compiling
[ConfigReloadPoller.cpp](https://github.com/contour-terminal/contour/blob/76de8fd7ad0e9252ccaa942c7b422b36630e7ccf/src/contour/cli/ConfigReloadPoller.cpp#L33-L40)
and Contour's native filesystem implementation.
The probe supplies a loader that reads a shell line and replaces the catalog payload and logging with stand-ins.
It exercises the daemon's decision to reload.
It does not run the GUI or parse YAML.

### Observed output

```text
Profile on disk: shell: /bin/bash
After profile edit: shell: /bin/fish
After main file timestamp change: shell: /bin/bash
```

Both changes should load Bash.
The workflow checks the file on disk and the main file control before asserting that the profile edit took effect.
Only a failure in the final assertion with Fish still selected reproduces this report.

## Check in the terminal

Start with a default profile in `profiles/main copy.yml` using `shell: /bin/fish`.
Keep the daemon and first session running.
Change just that profile to `shell: /bin/bash` and `arguments: [--login]`.
After several seconds open a new window.
It starts Fish on the affected build.
Update the modification time of `contour.yml` and wait for the daemon to log a reload.
The next window starts Bash while the original session stays in Fish.
