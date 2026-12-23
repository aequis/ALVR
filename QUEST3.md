# Quest 3 on Linux

The `quest3-linux` branch carries separate fixes on top of ALVR. Keep `main`
aligned with upstream. Use the source commit listed in the ALVR nightly
release, since the nightly distribution repository contains builds.

* **Game audio.** Enable PipeWire `RT_PROCESS` for the speaker stream only.
  This addresses repeated and skipped blocks. The callback still sends audio
  through ALVR's transport, which can block. Check for dropouts under load.
* **Head tracking.** On Linux x86-64, recognize stripped SteamVR 2.19.6 and
  2.19.7 render frames by image name, return offset and call signature.
  Keep upstream symbol lookup and reject unrecognized frames. Copy the first
  validated pose out of each frame. A new SteamVR binary may need its own
  verified signature. Do not extend the search to arbitrary stack frames.
* **Compositor startup.** SteamVR can reject the name `vrcompositor.real`.
  The wrapper creates `alvr-compositor/vrcompositor` beside the dashboard's
  backup as a relative symlink to that ELF. Existing scripts keep their
  original path. If alias creation fails the wrapper logs the error and tries
  the upstream path.

The nightly already handles delayed controller activation. No stable driver
patch, client modifications or machine-specific profiles are required by this branch.

## Rebase onto a nightly source commit

Start from a clean checkout. Set `SOURCE_COMMIT` to the upstream commit from the release. Configure the upstream remote once if absent.

```sh
git remote add upstream https://github.com/alvr-org/ALVR.git
git fetch upstream main
git switch quest3-linux
git branch backup/quest3-$(git rev-parse --short HEAD)
git rebase "${SOURCE_COMMIT:?Set SOURCE_COMMIT to the upstream commit}"
git submodule update --init --recursive
```


Review overlapping upstream fixes and drop redundant patches. Use
`git rebase --abort` to abandon a conflicting rebase.

## Verify

Use the repository Rust toolchain, Linux build dependencies, Vulkan headers,
libunwind, PipeWire and libdrm development files. If Vulkan headers are outside
the default include path, set `CPLUS_INCLUDE_PATH` to their include directory.

```sh
cargo build --locked -p alvr_audio -p alvr_vulkan_layer -p alvr_vrcompositor_wrapper
cargo test --locked -p alvr_vrcompositor_wrapper
g++ -std=c++17 -O2 tests/quest3_pose.cpp -lunwind -ldl -o target/quest3_pose
target/quest3_pose
```

For a complete streamer, follow upstream dependency preparation and run
`cargo xtask build-streamer`. Test with the matching Quest client over USB.
Confirm the compositor loads the built Vulkan layer, head movement matches the
image, both controllers respond, and game audio is clean. A successful build
alone cannot confirm headset behavior.
