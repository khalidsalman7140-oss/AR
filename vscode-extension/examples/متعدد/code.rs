// Rust: رقم تحقق للطلب (FNV-1a)
use super::Json;

fn checksum(args: &[Json]) -> Result<Json, String> {
    let text = args.first().ok_or("وسيط ناقص")?.str()?;
    let mut h: u32 = 0x811c9dc5;
    for b in text.bytes() { h = (h ^ b as u32).wrapping_mul(0x01000193); }
    Ok(Json::Str(format!("{:08x}", h)))
}
fn boom(_: &[Json]) -> Result<Json, String> { panic!("عطل") }

pub fn exports() -> Vec<(&'static str, super::Function)> { vec![("checksum", checksum), ("boom", boom)] }
