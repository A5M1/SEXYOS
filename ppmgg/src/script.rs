#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Step {
    pub command: String,
    pub delay_ms: u64,
    pub enabled: bool,
}

impl Step {
    pub fn new(command: impl Into<String>, delay_ms: u64) -> Self {
        Self {
            command: command.into(),
            delay_ms,
            enabled: true,
        }
    }
}

pub fn default_script(shot_a: &str, shot_b: &str) -> Vec<Step> {
    let mut steps = Vec::with_capacity(40);
    for _ in 0..30 {
        steps.push(Step::new("mouse_move -100 -100", 60));
    }
    steps.push(Step::new("mouse_move 30 40", 300));
    steps.push(Step::new("mouse_button 1", 300));
    steps.push(Step::new("mouse_button 0", 8_000));
    for key in ["r", "a", "n", "d"] {
        steps.push(Step::new(format!("sendkey {key}"), 600));
    }
    steps.push(Step::new(crate::qemu::screendump_command(shot_a), 1_500));
    steps.push(Step::new("sendkey ret", 4_000));
    steps.push(Step::new(crate::qemu::screendump_command(shot_b), 1_000));
    steps
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_macro_matches_original_script() {
        let steps = default_script("a.ppm", "b.ppm");
        assert_eq!(steps.len(), 40);
        assert_eq!(steps[0].command, "mouse_move -100 -100");
        assert_eq!(steps[0].delay_ms, 60);
        assert_eq!(steps[30].command, "mouse_move 30 40");
        assert_eq!(steps[31].command, "mouse_button 1");
        assert_eq!(steps[32].command, "mouse_button 0");
        assert_eq!(steps[32].delay_ms, 8_000);
        assert_eq!(steps[33].command, "sendkey r");
        assert_eq!(steps[37].command, "screendump \"a.ppm\"");
        assert_eq!(steps[38].command, "sendkey ret");
        assert_eq!(steps[39].command, "screendump \"b.ppm\"");
    }
}
