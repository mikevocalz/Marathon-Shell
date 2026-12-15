.pragma library

// Window-local logical coordinates. A stale rectangle after rotation must
// never strand the lock screen on a narrow sliver of the old display.
function resolve(width, height, raw) {
    const single = { split: false, primary: Qt.rect(0, 0, width, height), companion: Qt.rect(0, 0, 0, 0) };
    if (!raw)
        return single;
    let f;
    try {
        f = JSON.parse(raw);
    } catch (error) {
        return single;
    }
    if (!f || f.windowWidth !== width || f.windowHeight !== height ||
            (f.state !== "FLAT" && f.state !== "HALF_OPENED") ||
            (f.orientation !== "VERTICAL" && f.orientation !== "HORIZONTAL") ||
            (f.occlusionType !== "FULL" && f.occlusionType !== "NONE") ||
            typeof f.isSeparating !== "boolean" || (!f.isSeparating && f.occlusionType !== "FULL"))
        return single;
    const vertical = f.orientation === "VERTICAL";
    const b = f.bounds;
    if (!b || (vertical ? b.top !== 0 || b.bottom !== height : b.left !== 0 || b.right !== width))
        return single;
    const start = vertical ? b.left : b.top;
    const end = vertical ? b.right : b.bottom;
    const extent = vertical ? width : height;
    if (!Number.isInteger(start) || !Number.isInteger(end) || start <= 0 ||
            end < start || end >= extent || (f.occlusionType === "FULL" && start === end))
        return single;
    return {
        split: true,
        primary: vertical ? Qt.rect(0, 0, start, height) : Qt.rect(0, 0, width, start),
        companion: vertical ? Qt.rect(end, 0, width - end, height) : Qt.rect(0, end, width, height - end)
    };
}

// Grid pagination and Wayland rotation checks need the pane immediately,
// before the debounced global screen metrics catch up.
function viewport(win, fallback) {
    if (win && win.primaryPane !== undefined)
        return win.primaryPane;
    return win && win.width > 0 && win.height > 0 ? win : fallback;
}

// Feed simulated posture back through the native feature validator.
function simulate(width, height, posture, gap) {
    if (posture === "single")
        return resolve(width, height, "");
    const vertical = posture !== "tabletop";
    const extent = vertical ? width : height;
    const size = posture === "crease" ? 0 : Math.min(gap, Math.floor(extent / 4));
    const start = Math.floor((extent - size) / 2);
    const end = start + size;
    return resolve(width, height, JSON.stringify({
        windowWidth: width, windowHeight: height,
        orientation: vertical ? "VERTICAL" : "HORIZONTAL",
        state: posture === "book" && size ? "FLAT" : "HALF_OPENED",
        isSeparating: true, occlusionType: size ? "FULL" : "NONE",
        bounds: vertical ? {left:start, right:end, top:0, bottom:height}
                         : {left:0, right:width, top:start, bottom:end}
    }));
}
