//! Read only aggregate counters exposed to Settings by the current sandbox.
//! Missing permissions, drivers or Linux interfaces leave individual fields absent.
use std::fs;

fn cpu(text: &str) -> Option<(i64, i64)> {
    let mut fields = text.lines().next()?.split_whitespace();
    if fields.next()? != "cpu" {
        return None;
    }
    // Guest times are already included in user and nice. Count I/O wait as idle.
    let mut total = 0_i64;
    let mut idle = 0_i64;
    for index in 0..8 {
        let ticks = fields.next()?.parse::<i64>().ok().filter(|v| *v >= 0)?;
        total = total.checked_add(ticks)?;
        if index == 3 || index == 4 {
            idle += ticks;
        }
    }
    Some((total, idle))
}

fn memory(text: &str) -> Option<(i64, i64)> {
    let read_kib = |key: &str| {
        let line = text.lines().find_map(|line| line.strip_prefix(key))?;
        let mut fields = line.split_whitespace();
        let amount = fields.next()?.parse::<i64>().ok()?;
        (fields.next()? == "kB" && amount >= 0).then_some(amount)
    };
    let total = read_kib("MemTotal:")?;
    let available = read_kib("MemAvailable:")?;
    (total > 0 && available <= total).then_some((total, total - available))
}

fn gpu_percent(text: &str) -> Option<i64> {
    text.trim().parse().ok().filter(|v| (0..=100).contains(v))
}

pub(crate) fn sample() -> Vec<(&'static str, i64)> {
    let mut fields = Vec::with_capacity(5);
    let stat = fs::read_to_string("/proc/stat").ok();
    if let Some((total, idle)) = stat.as_deref().and_then(cpu) {
        fields.extend([("ticks", total), ("idle", idle)]);
    }
    let mem = fs::read_to_string("/proc/meminfo").ok();
    if let Some((total, used)) = mem.as_deref().and_then(memory) {
        fields.extend([("totalKiB", total), ("usedKiB", used)]);
    }
    // Do not infer utilization from clock frequencies or display refresh rate.
    for card in 0..4 {
        let path = format!("/sys/class/drm/card{card}/device/gpu_busy_percent");
        let value = fs::read_to_string(path).ok();
        if let Some(busy) = value.as_deref().and_then(gpu_percent) {
            fields.push(("gpu", busy));
            break;
        }
    }
    fields
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn excludes_guest_and_counts_wait_as_idle() {
        assert_eq!(cpu("cpu  2 3 4 5 6 7 8 9 1 2\ncpu0 4"), Some((44, 11)));
        assert_eq!(cpu("cpu0 2 3 4 5 6 7 8 9"), None);
        assert_eq!(cpu("cpu 2 3 4 5"), None);
        assert_eq!(cpu("cpu 2 3 4 5 -1 7 8 9"), None);
    }

    #[test]
    fn missing_is_distinct_from_idle() {
        assert_eq!(gpu_percent(" 0\n"), Some(0));
        assert_eq!(gpu_percent("101"), None);
        assert_eq!(gpu_percent("unknown"), None);
        assert_eq!(memory("MemTotal: 12 kB\nMemFree: 1 kB"), None);
        assert_eq!(memory("MemTotal: 12 kB\nMemAvailable: 13 kB"), None);
        let valid = "MemTotal: 12 kB\nMemFree: 1 kB\nMemAvailable:  8 kB";
        assert_eq!(memory(valid), Some((12, 4)));
    }
}
