use eframe::egui;

pub fn char_to_sendkey(ch: char) -> Option<String> {
    let key = match ch {
        'a'..='z' => ch.to_string(),
        'A'..='Z' => format!("shift-{}", ch.to_ascii_lowercase()),
        '0'..='9' => ch.to_string(),
        ' ' => "spc".to_string(),
        '\n' | '\r' => "ret".to_string(),
        '\t' => "tab".to_string(),
        '!' => "shift-1".to_string(),
        '@' => "shift-2".to_string(),
        '#' => "shift-3".to_string(),
        '$' => "shift-4".to_string(),
        '%' => "shift-5".to_string(),
        '^' => "shift-6".to_string(),
        '&' => "shift-7".to_string(),
        '*' => "shift-8".to_string(),
        '(' => "shift-9".to_string(),
        ')' => "shift-0".to_string(),
        '-' => "minus".to_string(),
        '_' => "shift-minus".to_string(),
        '=' => "equal".to_string(),
        '+' => "shift-equal".to_string(),
        '[' => "bracket_left".to_string(),
        '{' => "shift-bracket_left".to_string(),
        ']' => "bracket_right".to_string(),
        '}' => "shift-bracket_right".to_string(),
        '\\' => "backslash".to_string(),
        '|' => "shift-backslash".to_string(),
        ';' => "semicolon".to_string(),
        ':' => "shift-semicolon".to_string(),
        '\'' => "apostrophe".to_string(),
        '"' => "shift-apostrophe".to_string(),
        '`' => "grave_accent".to_string(),
        '~' => "shift-grave_accent".to_string(),
        ',' => "comma".to_string(),
        '<' => "shift-comma".to_string(),
        '.' => "dot".to_string(),
        '>' => "shift-dot".to_string(),
        '/' => "slash".to_string(),
        '?' => "shift-slash".to_string(),
        _ => return None,
    };
    Some(key)
}

pub fn special_key_to_sendkey(key: egui::Key) -> Option<&'static str> {
    use egui::Key;
    Some(match key {
        Key::Enter => "ret",
        Key::Escape => "esc",
        Key::Tab => "tab",
        Key::Backspace => "backspace",
        Key::Delete => "delete",
        Key::Insert => "insert",
        Key::Home => "home",
        Key::End => "end",
        Key::PageUp => "pageup",
        Key::PageDown => "pagedown",
        Key::ArrowUp => "up",
        Key::ArrowDown => "down",
        Key::ArrowLeft => "left",
        Key::ArrowRight => "right",
        Key::F1 => "f1",
        Key::F2 => "f2",
        Key::F3 => "f3",
        Key::F4 => "f4",
        Key::F5 => "f5",
        Key::F6 => "f6",
        Key::F7 => "f7",
        Key::F8 => "f8",
        Key::F9 => "f9",
        Key::F10 => "f10",
        Key::F11 => "f11",
        Key::F12 => "f12",
        _ => return None,
    })
}

pub fn printable_key_to_sendkey(key: egui::Key) -> Option<&'static str> {
    use egui::Key;
    Some(match key {
        Key::A => "a",
        Key::B => "b",
        Key::C => "c",
        Key::D => "d",
        Key::E => "e",
        Key::F => "f",
        Key::G => "g",
        Key::H => "h",
        Key::I => "i",
        Key::J => "j",
        Key::K => "k",
        Key::L => "l",
        Key::M => "m",
        Key::N => "n",
        Key::O => "o",
        Key::P => "p",
        Key::Q => "q",
        Key::R => "r",
        Key::S => "s",
        Key::T => "t",
        Key::U => "u",
        Key::V => "v",
        Key::W => "w",
        Key::X => "x",
        Key::Y => "y",
        Key::Z => "z",
        Key::Num0 => "0",
        Key::Num1 => "1",
        Key::Num2 => "2",
        Key::Num3 => "3",
        Key::Num4 => "4",
        Key::Num5 => "5",
        Key::Num6 => "6",
        Key::Num7 => "7",
        Key::Num8 => "8",
        Key::Num9 => "9",
        _ => return None,
    })
}

pub fn modifier_prefix(modifiers: egui::Modifiers) -> String {
    let mut parts = Vec::new();
    if modifiers.ctrl {
        parts.push("ctrl");
    }
    if modifiers.alt {
        parts.push("alt");
    }
    if modifiers.shift {
        parts.push("shift");
    }
    if modifiers.mac_cmd {
        parts.push("meta_l");
    }
    if parts.is_empty() {
        String::new()
    } else {
        parts.join("-") + "-"
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn maps_printable_characters() {
        assert_eq!(char_to_sendkey('a').as_deref(), Some("a"));
        assert_eq!(char_to_sendkey('Z').as_deref(), Some("shift-z"));
        assert_eq!(char_to_sendkey('7').as_deref(), Some("7"));
        assert_eq!(char_to_sendkey(' ').as_deref(), Some("spc"));
        assert_eq!(char_to_sendkey('\n').as_deref(), Some("ret"));
        assert_eq!(char_to_sendkey('?').as_deref(), Some("shift-slash"));
        assert_eq!(char_to_sendkey('_').as_deref(), Some("shift-minus"));
        assert_eq!(char_to_sendkey('"').as_deref(), Some("shift-apostrophe"));
        assert_eq!(char_to_sendkey('é'), None);
    }

    #[test]
    fn maps_special_keys() {
        assert_eq!(special_key_to_sendkey(egui::Key::Enter), Some("ret"));
        assert_eq!(special_key_to_sendkey(egui::Key::ArrowLeft), Some("left"));
        assert_eq!(special_key_to_sendkey(egui::Key::F12), Some("f12"));
        assert_eq!(special_key_to_sendkey(egui::Key::A), None);
    }
}
