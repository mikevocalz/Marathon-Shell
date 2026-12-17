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
            typeof f.isSeparating !== "boolean")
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
    // A flat inner display is a single app canvas. Keep the validated
    // fold for thumb typing even when the window is below tablet width.
    if (!f.isSeparating && f.occlusionType === "NONE") {
        if (f.state === "FLAT" && start === end && Math.min(start, extent - end) >= Math.min(160, extent / 4))
            single.foldPoint = vertical ? Qt.point(start, 0) : Qt.point(0, start);
        return single;
    }
    // Ignore edge cutouts and corrupt samples that could strand the PIN pad.
    // A fully occluding strip still leaves the larger side available.
    if (Math.min(start, extent - end) < Math.min(160, extent / 4)) {
        if (f.occlusionType !== "FULL")
            return single;
        const first = start >= extent - end;
        const origin = first ? 0 : end;
        const length = first ? start : extent - end;
        if (length < extent / 2)
            return single;
        return {
            split: true,
            primary: vertical ? Qt.rect(origin, 0, length, height) : Qt.rect(0, origin, width, length),
            companion: Qt.rect(0, 0, 0, 0)
        };
    }
    return {
        split: true,
        primary: vertical ? Qt.rect(0, 0, start, height) : Qt.rect(0, 0, width, start),
        companion: vertical ? Qt.rect(end, 0, width - end, height) : Qt.rect(0, end, width, height - end)
    };
}

// Grid pagination and Wayland rotation checks need the pane immediately,
// before the debounced global screen metrics catch up.
function viewport(win, fallback) {
    if (win && win.typingPane !== undefined)
        return win.typingPane;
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
    const size = posture === "crease" || posture === "flat" ? 0 : Math.min(gap, Math.floor(extent / 4));
    const start = Math.floor((extent - size) / 2);
    const end = start + size;
    return resolve(width, height, JSON.stringify({
        windowWidth: width, windowHeight: height,
        orientation: vertical ? "VERTICAL" : "HORIZONTAL",
        state: posture === "flat" || (posture === "book" && size) ? "FLAT" : "HALF_OPENED",
        isSeparating: posture !== "flat", occlusionType: size ? "FULL" : "NONE",
        bounds: vertical ? {left:start, right:end, top:0, bottom:height}
                         : {left:0, right:width, top:start, bottom:end}
    }));
}

// Turn the scene against the clockwise turn of a portrait R1. A compositor
// which already supplies a landscape surface owns its own transform.
function rotateForTyping(rabbit, active, width, height) {
    return rabbit && active && width < height;
}

// Widths are logical Qt pixels. A separating fold overrides the user's
// preference. On glass, keep both groups in thumb reach even on large slates.
function keyBanks(width, scale, leftEdge, rightEdge, compact, joined, foldPoint) {
    const book = leftEdge > 0 && rightEdge >= leftEdge && rightEdge < width;
    const inner = foldPoint && (foldPoint.x > 0 || foldPoint.y > 0);
    const optional = !book && !compact && width >= (inner ? 320 : 680) * scale;
    if (!book && (!optional || joined))
        return { split:false, optional:optional, first:width, second:0 };
    // Allow a compact gap on a flip phone. Use the actual flat crease if
    // both halves can hold five columns, otherwise balance the two sides.
    const gap = Math.round(width * (width < 500 * scale ? 0.055 : 0.12));
    const center = inner && foldPoint.x > 0 && Math.min(foldPoint.x, width - foldPoint.x) >= 160 * scale
        ? foldPoint.x : width / 2;
    const reach = 424 * scale;
    const pad = Math.round(10 * scale);
    return {
        split:true, optional:optional,
        first:Math.max(1, Math.min(reach, book ? leftEdge - pad : Math.floor(center - gap / 2))),
        second:Math.max(1, Math.min(reach, book ? width - rightEdge - pad : Math.floor(width - center - gap / 2)))
    };
}

// Share the middle letter of an odd row (G and V on English QWERTY).
// Maintain the original order for other alphabets, including RTL layouts.
function thumbRow(row, split, trailing) {
    if (!split)
        return row;
    const middle = row.length / 2;
    return trailing ? row.slice(Math.floor(middle)) : row.slice(0, Math.ceil(middle));
}
