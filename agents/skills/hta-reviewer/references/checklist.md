# HTA Reviewer Checklist

Use this checklist to identify specific technical issues.

## Thread Safety & Concurrency

- [ ] Are member variables guarded? Use `RTC_GUARDED_BY(checker_)`.
- [ ] Are methods asserting their thread context? Use
  `RTC_DCHECK_RUN_ON(&checker_)`.
- [ ] Is `SequenceChecker` initialized in the constructor?
- [ ] Avoid `BlockingCall` unless absolutely necessary (and justified).

## Modern C++ Standards

- [ ] **No \`rtc::\` namespace**: The \`rtc\` namespace is obsolete. Types
  should be in the \`webrtc\` namespace.
- [ ] **Pointers**: Use \`nullptr\`, never \`NULL\`.
- [ ] **Smart Pointers**: Prefer \`std::unique_ptr\` and \`absl::WrapUnique\`
  for local socket/resource management to ensure cleanup on all return paths.
- [ ] **String Views**: Prefer \`absl::string_view\` over \`std::string_view\`.
- [ ] **Span**: Use \`std::span\` for array views (migrated from \`ArrayView\`).
- [ ] **Time**: Use \`webrtc::Timestamp\` or \`webrtc::TimeDelta\` instead of
  raw \`int\` or \`int64_t\` for time values.
- [ ] **Logging**: Use \`AbslStringify\` in \`RTC_LOG\` statements. Avoid
  explicit \`.ToString()\` or \`TypeToString()\` calls for types that support
  stringification.

## API Design

- [ ] **New Virtual Methods**: If adding a virtual method to a base class,
  provide a default implementation (e.g., \`{ RTC_DCHECK_NOTREACHED(); }\`) to
  avoid breaking downstream implementations.
- [ ] **Visibility**: Is the \`visibility\` in \`BUILD.gn\` as restrictive as
  possible?
- [ ] **Field Trials**: Ensure field trials are passed from the \`Environment\`
  (e.g., in \`SdpOfferAnswerHandler\`) rather than relying on global state. Are
  new trials registered in \`g3doc/field-trials.md\`?

## Testing

- [ ] **Assertions**: Use \`ASSERT_EQ\` (or similar) instead of \`EXPECT_EQ\` if
  the condition is a prerequisite for the test's validity.
- [ ] **Boilerplate**: Avoid excessive setup code in integration tests; leverage
  existing fixtures or helper classes.

## Code Hygiene

- [ ] **No Commented-out Code**: If it's not needed, delete it.
- [ ] **No Trailing Spaces**: Clean up whitespace.
- [ ] **T_O_D_O markers**: Follow the format \`// T_O_D_O:
  issues.webrtc.org/XXXX - Description\`.
- [ ] **Naming**: Avoid overly shortened names (e.g., use \`InvalidParameters\`
  instead of \`InvParam\`).
- [ ] **Bug Prefixes**: Use \`chromium:XXXX\` for Chromium issues and
  \`webrtc:XXXX\` for WebRTC issues.
