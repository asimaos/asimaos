//! Asima OS versions are dotted numbers: the YYYY.MM.N structure (year, month, build number) from
//! 2027, and the earlier YYYY.MM.DD.N build versions; both compare in the same numeric order.

use std::cmp::Ordering;

pub fn parse(v: &str) -> Option<Vec<u64>> {
    let parts: Vec<u64> = v.split('.').map(|p| p.parse().ok()).collect::<Option<_>>()?;
    (parts.len() >= 2 && parts.len() <= 6).then_some(parts)
}

pub fn valid(v: &str) -> bool {
    parse(v).is_some()
}

pub fn compare(a: &str, b: &str) -> Option<Ordering> {
    Some(parse(a)?.cmp(&parse(b)?))
}

/// True when `a` is strictly newer than `b`.
pub fn newer(a: &str, b: &str) -> bool {
    compare(a, b) == Some(Ordering::Greater)
}

/// The public version people see: YYYY.MM.N. The earlier 2027.01.02 migration build's boot/update
/// identity carried a fourth compatibility part (2027.01.02.1) that is never shown; earlier
/// date-based versions (2026.12.20.1) stay as they are (D81, D85).
pub fn display(v: &str) -> String {
    let p: Vec<&str> = v.split('.').collect();
    let numeric = p.iter().all(|x| !x.is_empty() && x.chars().all(|c| c.is_ascii_digit()));
    if p.len() == 4 && numeric && p[0].parse::<u64>().is_ok_and(|y| y >= 2027) {
        format!("{}.{}.{}", p[0], p[1], p[2])
    } else {
        v.to_string()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ordering() {
        assert!(newer("2026.12.01.1", "2026.11.15.1"));
        assert!(newer("2026.11.15.2", "2026.11.15.1"));
        assert!(!newer("2026.11.15.1", "2026.11.15.1"));
        assert!(!newer("2026.11.01.9", "2026.11.15.1"));
        assert!(newer("2027.01.02.1", "2026.12.20.1"));
        assert!(newer("2027.01.03", "2027.01.02.1"));
        assert!(newer("2027.02.01", "2027.01.31"));
        assert!(newer("2027.02.01", "2027.01.02.1"));
        assert!(!newer("2026.12.20.1", "2027.01.02.1"));
        assert!(valid("2027.01.02"));
        assert!(valid("2027.01.02.1"));
        assert!(!valid("2026.11.x"));
        assert!(!valid("../etc"));
        assert_eq!(display("2027.01.02.1"), "2027.01.02");
        assert_eq!(display("2027.01.03"), "2027.01.03");
        assert_eq!(display("2026.12.20.1"), "2026.12.20.1");
    }
}
