chromium::import! {
    "//rtc_base:rust_add";
}

use rust_add::add;

#[test]
fn test_call_into_mixed_static_library() {
    assert_eq!(add(5, 7), 12)
}
