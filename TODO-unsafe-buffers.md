# TODO: Unsafe Buffer Path Migration

## Goal
Replace directory-level exemptions in `unsafe_buffers_paths.txt` with individual file exemptions for all files that currently fail the Clang `unsafe-buffers` check.

## Workflow
1. **Select Directory**: Pick a directory entry (e.g., `-api/`) from `unsafe_buffers_paths.txt`.
2. **Enable Check**: Remove the directory entry from `unsafe_buffers_paths.txt`.
3. **Identify Targets**: Find the build targets associated with that directory in its `BUILD.gn` file.
4. **Iterative Compilation**:
   - Run `autoninja --quiet -C out/Default <targets>`.
   - If a file fails with `error: unsafe buffer access`, add that specific file path (prefixed with `-`) to `unsafe_buffers_paths.txt`.
   - Repeat until the targets compile successfully.
5. **Verify**: Run a full build `autoninja --quiet -C out/Default` to ensure no other targets are broken.
6. **Repeat**: Proceed to the next directory.

## Current Progress
- [x] `stats/`
- [x] `logging/`
- [x] `examples/`
- [x] `pc/` (Updated upstream)
- [x] `common_audio/`
- [x] `api/`
- [x] `audio/`
- [x] `call/`
- [x] `common_video/`
- [x] `media/`
- [x] `rtc_base/`
- [x] `rtc_tools/`
- [x] `sdk/`
- [x] `test/`
- [x] `testing/`
- [ ] `third_party/` (Ignored - not WebRTC code)
- [x] `tools/`
- [x] `video/`
