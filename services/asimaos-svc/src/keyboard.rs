//! The start-up keyboard (D59): the XKB layout and optional variant the disk passphrase is typed
//! with at every start, and its console keymap for the text console before the desktop.

/// Whether `s` is a syntactically valid keyboard: "layout" or "layout:variant".
pub fn valid_keyboard(s: &str) -> bool {
    let (layout, variant) = s.split_once(':').unwrap_or((s, ""));
    let layout_ok = layout.len() <= 40
        && layout.chars().next().is_some_and(|c| c.is_ascii_lowercase())
        && layout.chars().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '_' || c == '-');
    let variant_ok = !s.contains(':')
        || (!variant.is_empty()
            && variant.len() <= 40
            && variant.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-'));
    layout_ok && variant_ok
}

/// The layout part of a keyboard ("bd:probhat" → "bd").
pub fn layout_of(s: &str) -> &str {
    s.split_once(':').map(|(l, _)| l).unwrap_or(s)
}

/// The variant part ("" when there is none).
pub fn variant_of(s: &str) -> &str {
    s.split_once(':').map(|(_, v)| v).unwrap_or("")
}

/// The console keymap (before the desktop starts) for an XKB layout.
pub fn console_keymap(layout: &str) -> String {
    match layout {
        "gb" | "ie" => "uk",
        "de" => "de-latin1",
        "fr" => "fr-latin1",
        "es" | "it" | "ru" | "ua" | "fi" | "hu" | "nl" => layout,
        "pt" => "pt-latin1",
        "br" => "br-abnt2",
        "pl" => "pl2",
        "se" => "sv-latin1",
        "no" => "no-latin1",
        "dk" => "dk-latin1",
        "tr" => "trq",
        "cz" => "cz-qwertz",
        "sk" => "sk-qwertz",
        "si" => "slovene",
        "hr" => "croat",
        "rs" => "sr-latin",
        "ro" => "ro_std",
        "bg" => "bg_bds-utf8",
        "gr" => "gr",
        "il" => "il",
        "ir" => "fa",
        "kz" => "kazakh",
        "kg" => "kyrgyz",
        "ge" => "ge",
        "by" => "by",
        "lt" => "lt",
        "lv" => "lv",
        "ee" => "et",
        "is" => "is-latin1",
        "ca" => "ca",
        "mk" => "mk",
        "jp" => "jp106",
        "ch" => "de_CH-latin1",
        _ => "us",
    }
    .to_string()
}

/// Rewrites /etc/asimaos/install.conf's start-up keyboard lines, keeping the rest.
pub fn install_conf_with_keyboard(conf: &str, keyboard: &str) -> String {
    let layout = layout_of(keyboard);
    let keymap = console_keymap(layout);
    let mut out: Vec<String> = conf
        .lines()
        .filter(|l| !l.starts_with("STARTUP_KEYBOARD=") && !l.starts_with("STARTUP_KEYMAP="))
        .map(String::from)
        .collect();
    if out.is_empty() {
        out.push(String::from("# Written by Asima OS."));
    }
    out.push(format!("STARTUP_KEYBOARD={keyboard}"));
    out.push(format!("STARTUP_KEYMAP={keymap}"));
    out.join("\n") + "\n"
}

/// /etc/vconsole.conf with this start-up keyboard's console keymap and XKB layout/variant.
pub fn vconsole_conf(keyboard: &str) -> String {
    format!(
        "KEYMAP={}\nXKBLAYOUT={}\nXKBVARIANT={}\n",
        console_keymap(layout_of(keyboard)),
        layout_of(keyboard),
        variant_of(keyboard)
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn keyboards() {
        assert!(valid_keyboard("us") && valid_keyboard("bd:probhat") && valid_keyboard("in:eng"));
        assert!(!valid_keyboard("US") && !valid_keyboard("bd:") && !valid_keyboard(""));
        assert_eq!(layout_of("bd:probhat"), "bd");
        assert_eq!(variant_of("bd:probhat"), "probhat");
        assert_eq!(variant_of("de"), "");
        assert_eq!(console_keymap("de"), "de-latin1");
        assert_eq!(console_keymap("gb"), "uk");
        assert_eq!(console_keymap("bd"), "us");
        let conf = install_conf_with_keyboard(
            "# Written by the Asima OS Installer.\nINSTALLED_VERSION=2027.01.03\nENCRYPTED=yes\nSTARTUP_KEYBOARD=us\nSTARTUP_KEYMAP=us\n",
            "bd:probhat",
        );
        assert!(conf.contains("INSTALLED_VERSION=2027.01.03"));
        assert!(conf.contains("STARTUP_KEYBOARD=bd:probhat"));
        assert!(conf.contains("STARTUP_KEYMAP=us"));
        assert_eq!(conf.matches("STARTUP_KEYBOARD=").count(), 1);
        assert_eq!(vconsole_conf("bd:probhat"), "KEYMAP=us\nXKBLAYOUT=bd\nXKBVARIANT=probhat\n");
    }
}
