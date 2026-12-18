pragma ComponentBehavior: Bound
import QtQuick

// The Qt host has no Fabric accessibility bridge by default. These nodes expose
// the Tron controls to assistive technology without drawing or taking touches.
Item {
    id: root

    required property var snapshot
    signal invoked(string action, int version)

    readonly property int submitKind: snapshot?.submitKind ?? 0
    readonly property int submitWidth: count ? Math.floor((width - 8) / 2) : width
    readonly property int count: snapshot?.matchCount ?? 0
    readonly property int position: snapshot?.matchPosition ?? 0
    readonly property int side: Math.max(44, Math.floor(width / 4))
    readonly property bool more: position > 0 && count > 1

    Repeater {
        model: root.submitKind && !root.position ? (root.count ? ["review", "submit"] : ["submit"]) : !root.count ? [] : !root.position ? ["review"] : root.more ? ["edit", "accept", "next"] : ["edit", "accept"]

        delegate: Item {
            required property string modelData
            readonly property bool secondary: modelData === "edit" || modelData === "next"
            objectName: "searchAction_" + modelData
            x: modelData === "submit" ? root.width - root.submitWidth : modelData === "next" ? root.width - root.side : modelData === "accept" ? root.side + 8 : 0
            width: modelData === "submit" ? root.submitWidth : modelData === "review" && root.submitKind ? root.width - root.submitWidth - 8 : secondary ? root.side : root.width - x - (root.more ? root.side + 8 : 0)
            height: root.height
            Accessible.role: Accessible.Button
            Accessible.name: {
                if (modelData === "submit")
                    return root.submitKind === 2 ? qsTr("Go to address") : qsTr("Search the web");
                if (modelData === "review")
                    return root.count === 1 ? qsTr("Review 1 match") : qsTr("Review %1 matches").arg(root.count);
                if (modelData === "edit")
                    return qsTr("Edit search");
                if (modelData === "next")
                    return qsTr("Next match");
                return (root.snapshot?.switchTab ? qsTr("Switch to tab, %1 of %2") : qsTr("Open page, %1 of %2")).arg(root.position).arg(root.count);
            }
            Accessible.onPressAction: {
                if (visible && enabled && root.snapshot)
                    root.invoked(modelData === "submit" ? "submitAddress" : modelData === "edit" ? "cancelMatch" : modelData === "accept" ? "acceptMatch" : "previewMatch", root.snapshot.revision);
            }
        }
    }
}
