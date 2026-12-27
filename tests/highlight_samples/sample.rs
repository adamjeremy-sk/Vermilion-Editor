//! The module's comment
#![allow(dead_code)]
use std::collections::HashMap;
/* one /* inside another */ still a comment */
#[derive(Debug, Clone)]
pub struct Point<'a, T: Copy> { x: i32, name: &'a str, other: Option<T> }
impl<'a> Point<'a, u8> {
    pub fn new() -> Self { let mut n = 0xff_u32; loop { break; } println!("{} {:?}", n, 'c'); }
}
const RAW: &str = r#"a "raw" string"#;
static BYTES: &[u8] = b"\x00\n";
