#pragma once

#include <QRectF>
#include <QTransform>

// The keyboard rect to report while a client's surface item has the focus.
//
// Qt's compositor sends a text-input v2 client input_panel_state with the
// keyboard rect intersected with the focused item and moved to the item's
// top-left, in window pixels (qtwayland qwaylandtextinput.cpp,
// sendInputPanelState). The client reads it in its own surface coordinates.
// A native client's item is sized in the client's pixels and scaled up by
// its native scale (WaylandShellSurfaceItem.clientScale), so at 2 the client
// would hear a keyboard twice as tall and twice as far down as it is. This
// returns the rect that Qt's arithmetic turns into the covered part in the
// item's own coordinates. An item that is only moved, as the shell's own
// apps are, gets `keyboard` back unchanged.
//
// An item drawn smaller than its pixels (scaled to fit) has the result
// clipped to its size on screen: Qt intersects with that before translating.
inline QRectF clientKeyboardRect(const QRectF &keyboard, const QRectF &item,
                                 const QTransform &itemToWindow) {
    if (keyboard.isEmpty() || itemToWindow.type() <= QTransform::TxTranslate)
        return keyboard;
    bool             invertible   = false;
    const QTransform windowToItem = itemToWindow.inverted(&invertible);
    const QRectF     onScreen     = itemToWindow.mapRect(item);
    const QRectF     covered      = onScreen.intersected(keyboard);
    if (!invertible || covered.isEmpty())
        return {};
    return windowToItem.mapRect(covered).translated(onScreen.topLeft() - item.topLeft());
}
