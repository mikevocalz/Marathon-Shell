.pragma library

// Columns by width in Silica units (screen pixels / pixel ratio): five across
// phones, one per 135 units on wide screens, fewer where a large interface
// size leaves a column too narrow for "Calculator" at Theme.fontSizeTiny.
// The pager and the grid pages share it.
function columns(screenWidth, pixelRatio, forcedColumns, compact) {
    const width = screenWidth / (pixelRatio || 1);
    if (compact) {
        // Respect user density within the physical width of the panel.
        const limit = Math.max(2, Math.min(5, Math.floor(screenWidth / 112)));
        const preferred = forcedColumns > 0 ? forcedColumns : width < 420 ? 3 : width < 510 ? 4 : 5;
        return Math.min(limit, preferred);
    }
    if (forcedColumns > 0)
        return forcedColumns;
    if (width < 420)
        return 3;
    if (width < 510)
        return 4;
    return Math.max(5, Math.floor(width / 135));
}

function rows(screenHeight, iconSize, compact) {
    if (compact)
        return Math.max(1, Math.min(screenHeight >= 600 ? 3 : 2, Math.floor((screenHeight - 160) / (iconSize * 1.55))));
    return Math.max(3, Math.round(screenHeight * 0.75 / (iconSize * 1.5 * 1.4)));
}

function pageCount(appCount, itemsPerPage) {
    return Math.max(1, Math.ceil(appCount / itemsPerPage));
}

// -1 means no movement. The first detent reveals the nearest end of
// the current page, even when the last row is incomplete.
function wheelIndex(page, selected, capacity, count, direction) {
    const start = page * capacity;
    if (page < 0 || capacity <= 0 || start >= count || Math.abs(direction) !== 1)
        return -1;
    const end = Math.min(start + capacity, count) - 1;
    if (selected < 0 || start + selected > end)
        return direction > 0 ? start : end;
    const next = start + selected + direction;
    return next >= 0 && next < count ? next : -1;
}
