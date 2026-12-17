.pragma library
.import "../../apps/clock/ClockLogic.js" as Clock

function valid(a) {
    return a && typeof a.enabled === "boolean" && typeof a.time === "string" &&
        /^([01][0-9]|2[0-3]):[0-5][0-9]$/.test(a.time) &&
        Array.isArray(a.repeat) && a.repeat.length <= 7 &&
        a.repeat.every((d,i) => Number.isInteger(d) && d >= 0 && d <= 6 && a.repeat.indexOf(d) === i) &&
        Number.isSafeInteger(a.due) && a.due >= 0 && a.due < 8640000000000000 &&
        (a.enabled === (a.due > 0))
}
function schedule(time, days, enabled, now) {
    const alarm = {time:time, repeat:days.slice(), enabled:enabled, due:0}
    const when = Clock.nextOccurrence(alarm,now)
    if (when) alarm.due = when.getTime()
    return alarm
}
// Use the stored occurrence for one-shot alarms. Advancing late repeat
// alarms from the current local date skips missed days and DST duplicates.
function advance(rows, now) {
    const time = now.getTime()
    const fired = []
    const next = rows.map((a,i) => {
        if (!a.enabled || a.due > time) return a
        if (time - a.due < 120000) fired.push(i)
        return schedule(a.time,a.repeat,a.repeat.length > 0,now)
    })
    return {rows:next,fired:fired}
}
function nextTime(rows, snooze) {
    let first = snooze
    for (const a of rows)
        if (a.enabled && (!first || a.due < first)) first = a.due
    return first
}
