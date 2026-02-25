# Objective
Transition the WebRTC codebase to compile all targets, including tests, with `deprecate_plan_b=true` and without global suppression of deprecation warnings. This ensures that any new usage of Plan B APIs is caught at compile time and that legacy usage is explicitly marked and suppressed locally where necessary.

# Key Files & Context
- `webrtc.gni`: Defines the `deprecate_plan_b` GN argument and the `rtc_test` template.
- `BUILD.gn`: Defines the `suppress_plan_b_deprecation` config which is currently applied to all tests.
- `rtc_base/system/plan_b_only.h`: Provides the `PLAN_B_ONLY` macro and suppression macros (`RTC_ALLOW_PLAN_B_DEPRECATION_BEGIN/END`).
- `g3doc/plan_b_removal.md`: Documentation on the Plan B deprecation process.

# Where to suppress
When choosing where to apply suppressions, use a scope that is as small as
reasonable. For tests that depend on PLAN_B_ONLY functions, suppressing
for the whole test may be appropriate. 
Don't apply the suppression to a whole file.

If you find suppressions that apply to a whole file, remove them and add smaller suppressions as appropriate.

Don't run tests. These currently cause the Gemini-cli runtime to break.

Don't make irrelevant changes.

# Implementation Steps
1. **Initialize Documentation**:
   - Create `g3doc/todo/plan_b_markup_in_tests.md` with this plan (Done).
2. **Remove Global Suppression**:
   - Modify `webrtc.gni` to remove the automatic addition of `:suppress_plan_b_deprecation` to `rtc_test` targets.
3. **Iterative Identification and Fix (Repeat until all targets build)**:
   - **Expose Warnings**: Ensure `webrtc.gni` does NOT have global suppression.
   - **Identify Failures**: Build a major test target (e.g., `peerconnection_unittests`).
   - **Apply Local Suppressions**: Change **no more than 10** files by wrapping failures with `RTC_ALLOW_PLAN_B_DEPRECATION_BEGIN/END`.
   - **Verify Iteration**: 
     1. Re-enable global suppression in `webrtc.gni`.
     2. Verify the target builds successfully.
   - **Commit**: Commit the local suppressions with a descriptive message.
4. **Final Migration**:
   - For tests that don't strictly require Plan B, migrate them to Unified Plan (e.g., using `AddTrack`) instead of just suppressing the warning.
5. **Cleanup**:
   - Once all tests compile without global suppression, remove the `suppress_plan_b_deprecation` config from the root `BUILD.gn`.
   - Update `g3doc/plan_b_removal.md` with any new patterns discovered.

# Verification & Testing
1. **Compilation**: Ensure a full build of all targets passes with `deprecate_plan_b=true`.
2. **Test Execution**:
   - `gtest-parallel out/Default/rtc_unittests`
   - `gtest-parallel out/Default/rtc_pc_unittests`
   - `gtest-parallel out/Default/peerconnection_unittests`
   Ensure no regressions in test functionality.
