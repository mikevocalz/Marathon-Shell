pragma ComponentBehavior: Bound

import MarathonOS.Shell 1.0
import QtQuick
import QtQml.Models
import QtQuick.Layouts
import Sailfish.Silica 1.0 as Silica
import Marathon.Silica 1.0 as Silica
import Marathon.Silica 1.0 as MarathonControls
import "../core/Agenda.js" as Agenda
import "../core/Clock.js" as Clock

// The Hub: today's date and calendar agenda,
// then the notifications by day, on the lightly frosted ambience. Like
// BB10's Hub it narrows to one source, here with a row of filter chips.
Rectangle {
    id: hub

    property bool isInPeekMode: false
    readonly property bool showRail: !isInPeekMode && width >= Math.max(9 * Silica.Theme.itemSizeLarge, 36 * Silica.Theme.fontSizeMedium) && (NotificationService.count > 0 || sources.length > 0)
    // Peeking over the screen, what it frosts, bottom to top; empty, the ambience.
    property list<Item> backdrops
    property double refreshedAt: Date.now()
    property var agenda: []
    // An app id narrows the list to that app; "" shows everything.
    property string filterApp: ""
    // Independent of source filtering: both can be active at once.
    property bool unreadOnly: false
    // The apps with notifications, newest first: { app, label, unread }.
    property var sources: []

    function refreshSources() {
        const apps = NotificationService.sources();
        sources = apps.map(s => ({
                    "app": s.appId,
                    "label": sourceLabel(s.appId, s.name || ""),
                    "unread": s.unread
                }));
        if (filterApp !== "" && !apps.some(s => s.appId === filterApp))
            filterApp = "";
    }

    // "Today", "Yesterday", a weekday within the week, then the date.
    function dayLabel(day) {
        const date = new Date(day + "T00:00:00");
        const today = new Date(refreshedAt);
        today.setHours(0, 0, 0, 0);
        const days = Math.round((today - date) / 86400000);
        if (days <= 0)
            return qsTr("Today");
        if (days === 1)
            return qsTr("Yesterday");
        if (days < 7)
            return Qt.locale().dayName(date.getDay(), Locale.LongFormat);
        //: Qt date format pattern: keep the letters d, M, y; reorder or add separators only. Day and month for notification group headings, e.g. 26 October
        return Qt.formatDate(date, qsTr("d MMMM"));
    }
    readonly property bool overlayOpen: weatherSheet.open || taskCapture.open

    // Back: true when it closed the weather.
    function closeOverlay() {
        return taskCapture.back() || weatherSheet.back();
    }

    function dismissOverlay() {
        weatherSheet.open = false;
        taskCapture.open = false;
    }

    // The events saved on this device could not be read: an agenda without
    // them is not an empty day.
    property bool localAgendaFailed: false
    readonly property bool accountAgendaFailed: CalendarEventsClient.state === "unavailable"

    function refreshAgenda() {
        let events = SettingsManagerCpp.get("calendar/events", []);
        let failed = false;
        if (typeof events === "string") {
            try {
                events = JSON.parse(events);
            } catch (e) {
                events = [];
                failed = true;
            }
        }
        hub.localAgendaFailed = failed;
        hub.agenda = Agenda.forDay(events.concat(CalendarEventsClient.events), new Date());
    }

    onVisibleChanged: {
        if (visible) {
            refreshedAt = Date.now();
            refreshAgenda();
            WeatherClient.refresh();
            CalendarEventsClient.refresh();
        } else {
            dismissOverlay();
        }
    }
    Component.onCompleted: {
        refreshAgenda();
        WeatherClient.refresh();
        CalendarEventsClient.refresh();
        refreshSources();
    }

    Connections {
        target: SystemStatusStore
        enabled: hub.visible
        function onTimeStringChanged() {
            hub.refreshedAt = Date.now();
        }
    }

    Connections {
        target: CalendarEventsClient
        function onEventsChanged() {
            hub.refreshAgenda();
        }
    }

    Connections {
        target: NotificationService
        function onRowsInserted() {
            Qt.callLater(hub.refreshSources);
        }
        function onRowsRemoved() {
            Qt.callLater(hub.refreshSources);
        }
        function onModelReset() {
            Qt.callLater(hub.refreshSources);
        }
        function onDataChanged() {
            Qt.callLater(hub.refreshSources);
        }
    }

    Connections {
        target: AppModel
        function onCountChanged() {
            Qt.callLater(hub.refreshSources);
        }
        function onModelReset() {
            Qt.callLater(hub.refreshSources);
        }
        function onDataChanged() {
            Qt.callLater(hub.refreshSources);
        }
    }

    SortFilterProxyModel {
        id: shownNotifications

        model: NotificationService
        filters: [
            ValueFilter {
                roleName: "appId"
                value: hub.filterApp
                enabled: hub.filterApp !== ""
            },
            ValueFilter {
                roleName: "isRead"
                value: false
                enabled: hub.unreadOnly
            }
        ]
    }

    // clickNotification opens the sender's app, if one is installed.
    function openNotification(notifId, appId) {
        NotificationService.clickNotification(notifId);
        NotificationService.markAsRead(notifId);
        if (appId && isInPeekMode)
            closed();
    }

    signal closed

    // The ambience, or the screen it peeks over, frosted.
    color: "transparent"

    // The window's size, not the hub's: the peek animates the hub's width,
    // and each new size would reload the blurred wallpaper mid-animation.
    KeelAmbienceBackground {
        id: ambience

        visible: hub.backdrops.length === 0
        width: hub.width
        height: hub.height
        wallpaper: AmbienceService.wallpaperUrl
        toneOpacity: 0.4
        light: AmbienceService.light
        brightest: AmbienceService.brightest
        darkest: AmbienceService.darkest
    }

    Rectangle {
        width: hub.width
        height: hub.height
        visible: hub.backdrops.length > 0
        color: MColors.elev0
    }
    AppBackdropBlur {
        width: hub.width
        height: hub.height
        sources: hub.backdrops
        sourceRect: Qt.rect(0, 0, width, height)
        blurMax: MBlur.xl
        saturation: 0.8
        brightness: -0.05
        tint: Silica.Theme.rgba(MColors.night, 0.63)
    }

    // On a tablet the sources stay put while messages scroll. Both layouts
    // use the same filters, list instance, reply fields and dismissal model.
    Rectangle {
        id: sourceRail
        objectName: "hubSourceRail"
        visible: hub.showRail
        width: visible ? Math.min(hub.width * 0.32, Silica.Theme.itemSizeLarge * 4) : 0
        height: parent.height
        color: MColors.inkGlass

        Flickable {
            anchors.fill: parent
            anchors.topMargin: Constants.statusBarHeight
            anchors.bottomMargin: Constants.bottomBarHeight
            contentHeight: sourceColumn.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: sourceColumn
                width: sourceRail.width
                topPadding: Silica.Theme.paddingLarge
                spacing: Silica.Theme.paddingSmall
                Silica.Label {
                    x: Silica.Theme.horizontalPageMargin
                    width: Math.max(0, parent.width - 2 * x)
                    text: qsTr("Hub")
                    font.pixelSize: MTypography.sizeTitle1
                    font.weight: MTypography.weightDemiBold
                    Accessible.role: Accessible.Heading
                    wrapMode: Text.Wrap
                }
                Repeater {
                    model: hub.showRail ? [
                        {
                            label: qsTr("All"),
                            app: ""
                        },
                        {
                            label: qsTr("Unread")
                        }
                    ].concat(hub.sources) : []
                    delegate: Silica.BackgroundItem {
                        id: sourceButton
                        required property int index
                        required property var modelData
                        readonly property bool chosen: index === 1 ? hub.unreadOnly : hub.filterApp === modelData.app
                        width: sourceColumn.width
                        height: Math.max(Silica.Theme.itemSizeSmall, sourceName.implicitHeight + 2 * Silica.Theme.paddingMedium)
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: unreadCount.visible ? sourceName.text + " " + unreadCount.text : sourceName.text
                        Accessible.selected: chosen
                        function selectSource() {
                            if (index === 1)
                                hub.unreadOnly = !hub.unreadOnly;
                            else
                                hub.filterApp = chosen ? "" : modelData.app;
                        }
                        onClicked: selectSource()
                        Keys.onReturnPressed: selectSource()
                        Keys.onSpacePressed: selectSource()
                        Rectangle {
                            anchors.fill: parent
                            color: sourceButton.chosen ? MColors.selectionWash : "transparent"
                            border.color: sourceButton.activeFocus ? MColors.accent : "transparent"
                        }
                        Rectangle {
                            width: Silica.Theme.paddingSmall
                            height: parent.height
                            visible: sourceButton.chosen
                            color: MColors.accent
                        }
                        Silica.Label {
                            id: sourceName
                            x: Silica.Theme.horizontalPageMargin
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(0, parent.width - 2 * x - (unreadCount.visible ? unreadCount.width + Silica.Theme.paddingSmall : 0))
                            textFormat: Text.PlainText
                            text: sourceButton.modelData.label
                            font.weight: sourceButton.chosen ? Font.DemiBold : Font.Normal
                            color: sourceButton.chosen ? MColors.accent : MColors.textPrimary
                            wrapMode: Text.Wrap
                        }
                        Silica.Label {
                            id: unreadCount
                            anchors.right: parent.right
                            anchors.rightMargin: Silica.Theme.horizontalPageMargin
                            anchors.verticalCenter: parent.verticalCenter
                            visible: sourceButton.modelData.unread > 0
                            text: String(sourceButton.modelData.unread || "")
                            font.pixelSize: Silica.Theme.fontSizeSmall
                            font.weight: Font.DemiBold
                            color: MColors.accent
                        }
                    }
                }
            }
        }
    }

    Silica.SilicaListView {
        id: list

        objectName: "hubList"
        anchors.fill: parent
        anchors.leftMargin: sourceRail.width
        clip: true
        model: shownNotifications
        spacing: 0
        // cacheBuffer must be non-negative — the height transition
        // through 0 during peek expand briefly produces an
        // intermediate that Qt complains about. Clamp to 0.
        cacheBuffer: Math.max(0, height * 2)
        reuseItems: true

        // At the top it stays at the top: a new row, or the filter chips
        // appearing once a second app posts, grow the list above its first
        // row and would push the date out of view.
        property bool atTop: true
        onMovementStarted: atTop = false
        onMovementEnded: atTop = atYBeginning
        onOriginYChanged: if (atTop)
            Qt.callLater(() => {
                if (list.atTop)
                    list.contentY = list.originY;
            })

        add: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: MMotion.durationFor("entrance")
                easing.type: Easing.OutCubic
            }
        }

        // Rows make room for a new one; an interrupted add still ends opaque.
        // A dismissed row animates its own exit (MHubRow).
        displaced: Transition {
            NumberAnimation {
                property: "y"
                duration: MMotion.moderate
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "opacity"
                to: 1
                duration: MMotion.moderate
                easing.type: Easing.OutCubic
            }
        }

        section.property: "day"
        section.delegate: Silica.SectionHeader {
            required property string section

            text: hub.dayLabel(section)
        }

        Silica.PullDownMenu {
            visible: list.count > 0

            Silica.MenuItem {
                objectName: "clearNotifications"
                text: qsTr("Clear notifications")
                onClicked: NotificationService.dismissAllNotifications()
            }
        }

        // ── Today: the date, then the calendar's agenda ─────────
        header: Column {
            id: header

            x: Silica.Theme.horizontalPageMargin
            width: list.width - 2 * x
            topPadding: Constants.statusBarHeight + Silica.Theme.paddingLarge
            spacing: Silica.Theme.paddingMedium
            bottomPadding: Silica.Theme.paddingLarge

            Silica.Label {
                width: parent.width
                visible: !hub.showRail
                text: qsTr("Hub")
                font.pixelSize: MTypography.sizeTitle1
                font.weight: MTypography.weightDemiBold
                Accessible.role: Accessible.Heading
                wrapMode: Text.Wrap
            }

            Silica.Label {
                width: parent.width
                wrapMode: Text.Wrap
                // Re-read when the date string turns over at midnight.
                //: Qt date format pattern: keep the letters d, M, y; reorder or add separators only. Weekday, day and month for the date heading, e.g. Monday, 26 October
                text: Qt.formatDate(SystemStatusStore.dateString ? new Date() : new Date(), qsTr("dddd, d MMMM"))
                color: hub.showRail ? MColors.textPrimary : Silica.Theme.secondaryHighlightColor
                font.pixelSize: hub.showRail ? MTypography.sizeTitle3 : Silica.Theme.fontSizeSmall
                font.weight: hub.showRail ? Font.DemiBold : Font.Normal
            }

            HubWeather {
                id: hubWeather

                width: parent.width
                onOpenRequested: {
                    weatherSheet.open = true;
                    weatherSheet.choosing = hubWeather.current === null;
                }
            }

            Silica.Button {
                objectName: "hubResumeTaskCapture"
                visible: taskCapture.hasDraft
                text: taskCapture.hasTask ? qsTr("Task in Notes") : qsTr("Resume task capture")
                onClicked: taskCapture.open = true
            }

            Repeater {
                objectName: "hubAgendaEntries"
                model: hub.agenda

                Item {
                    id: entry

                    required property var modelData

                    objectName: "hubAgendaEntry"
                    width: header.width
                    height: agendaText.implicitHeight + Silica.Theme.paddingSmall * 2

                    Rectangle {
                        width: Math.max(2, Math.round(Silica.Theme.paddingSmall / 3))
                        height: parent.height
                        color: Silica.Theme.highlightColor
                    }
                    GridLayout {
                        id: agendaText

                        x: Silica.Theme.paddingMedium
                        y: Silica.Theme.paddingSmall
                        width: parent.width - x
                        // Keep both fields readable when the clock's suffix,
                        // translation or text size leaves no room beside it.
                        columns: entryTime.implicitWidth + columnSpacing + entryTitle.implicitWidth <= width ? 2 : 1
                        columnSpacing: Silica.Theme.paddingMedium
                        rowSpacing: Silica.Theme.paddingSmall

                        Silica.Label {
                            id: entryTime

                            objectName: "hubAgendaTime"
                            Layout.minimumWidth: 0
                            Layout.fillWidth: agendaText.columns === 1
                            text: entry.modelData.allDay ? qsTr("All day") : hub.agendaTime(entry.modelData.time)
                            color: Silica.Theme.secondaryColor
                            font.pixelSize: Silica.Theme.fontSizeExtraSmall
                            wrapMode: Text.Wrap
                        }
                        Silica.Label {
                            id: entryTitle

                            objectName: "hubAgendaTitle"
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                            text: entry.modelData.title + (entry.modelData.recurrenceIncomplete ? qsTr(" · Series preview") : "")
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            Silica.Label {
                objectName: "hubAgendaError"
                width: parent.width
                visible: hub.localAgendaFailed || hub.accountAgendaFailed
                text: hub.localAgendaFailed ? qsTr("Couldn't read the events saved on this device.") : qsTr("Couldn't refresh account calendars. Showing the events already loaded.")
                color: Silica.Theme.secondaryHighlightColor
                font.pixelSize: Silica.Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }

            // BB10's account list as chips: one per app, with what is
            // unread. Unread triage is useful even with a single source.
            Flickable {
                objectName: "hubFilters"
                width: parent.width + Silica.Theme.horizontalPageMargin
                height: Silica.Theme.itemSizeExtraSmall
                contentWidth: chips.width
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                visible: !hub.showRail && (hub.sources.length > 1 || NotificationService.count > 0)

                Row {
                    id: chips

                    Silica.FilterChip {
                        text: qsTr("All")
                        checked: hub.filterApp === ""
                        automaticCheck: false
                        onClicked: hub.filterApp = ""
                    }

                    Silica.FilterChip {
                        objectName: "hubUnreadFilter"
                        text: qsTr("Unread")
                        checked: hub.unreadOnly
                        automaticCheck: false
                        onClicked: hub.unreadOnly = !hub.unreadOnly
                    }

                    Repeater {
                        model: hub.sources

                        Silica.FilterChip {
                            required property var modelData

                            text: modelData.unread > 0 ? modelData.label + " " + modelData.unread : modelData.label
                            checked: hub.filterApp === modelData.app
                            automaticCheck: false
                            onClicked: hub.filterApp = checked ? "" : modelData.app
                        }
                    }
                }
            }

            // Only when there is nothing at all: one quiet line. Without the
            // notification server apps' notifications can't arrive, so an
            // empty list doesn't mean there are none.
            Silica.Label {
                objectName: "hubEmptyState"
                width: parent.width
                visible: hub.agenda.length === 0 && list.count === 0
                text: !NotificationService.available ? qsTr("Couldn't load notifications") : hub.unreadOnly ? qsTr("No unread notifications") : qsTr("No notifications")
                color: Silica.Theme.secondaryColor
                font.pixelSize: Silica.Theme.fontSizeSmall
            }
        }

        // Reserve clearance for the viewport action while items exist. Both
        // atYBeginning and effective visibility depend on this content's
        // geometry; using either here creates a scroll/height feedback loop.
        footer: Item {
            width: list.width
            height: (hub.isInPeekMode ? Silica.Theme.paddingLarge : Silica.Theme.itemSizeMedium) + (list.count > 0 ? newestNotifications.height + 2 * Silica.Theme.paddingLarge : 0)
        }

        delegate: MHubRow {
            required property var model
            required property int index
            required property string appId
            required property string title
            required property string body
            required property string icon
            required property var timestamp
            required property bool isRead

            width: list.width

            // The freedesktop app_name is a display name picked by the
            // sender -- "Messages", "Thunderbird". Fold it once here so
            // every helper below compares against the same key.
            readonly property string appKey: String(appId || "").toLowerCase()
            // People get their monogram; anything else its app, as BB10
            // marked each row with its service.
            readonly property bool fromPerson: ["messages", "phone", "call", "email", "mail"].indexOf(appKey) >= 0
            // AppModel.count: look again once the apps have loaded.
            readonly property string appIcon: fromPerson || AppModel.count === 0 ? "" : (AppModel.findById(appKey).icon || "")

            unread: !isRead
            avatarText: appIcon ? "" : hub.monogramFor(title, appKey)
            avatarIcon: appKey === "phone" ? "phone" : appKey === "messages" ? "user" : ""
            image: icon || appIcon
            glyphReplacesMonogram: appKey !== "messages"
            actions: model.actions || []
            actionIcons: !!model.actionIcons
            name: title
            time: hub.relativeTime(timestamp)
            account: hub.accountFor(appId)
            snippet: body
            ongoing: !!model.ongoing
            progress: model.ongoing ? model.progress : -1
            canCreateTask: true

            onActivated: hub.openNotification(model.id, appId)
            onDismissed: NotificationService.dismissNotification(model.id)
            onActionInvoked: key => NotificationService.triggerAction(model.id, key)
            onReplied: text => NotificationService.reply(model.id, text)
            onCreateTaskRequested: taskCapture.capture(model.id, timestamp, title, body, hub.sourceLabel(appId, ""))
        }
    }

    // What scrolls up fades out under the status bar.
    Rectangle {
        x: list.x
        width: list.width
        height: Constants.statusBarHeight + Silica.Theme.paddingLarge
        gradient: Gradient {
            GradientStop {
                position: 0.6
                color: Silica.Theme.rgba("black", 0.85)
            }
            GradientStop {
                position: 1.0
                color: "transparent"
            }
        }
        visible: !list.atYBeginning
    }

    Rectangle {
        anchors.bottom: parent.bottom
        x: list.x
        width: list.width
        height: Silica.Theme.itemSizeMedium + Silica.Theme.paddingLarge + (list.atYBeginning ? 0 : newestNotifications.height + Silica.Theme.paddingLarge)
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "transparent"
            }
            GradientStop {
                position: 0.5
                color: Silica.Theme.rgba("black", 0.85)
            }
        }
        visible: newestNotifications.visible || (!hub.isInPeekMode && !list.atYEnd)
    }

    MarathonControls.Button {
        id: newestNotifications

        objectName: "newestNotifications"
        anchors.horizontalCenter: list.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: (hub.isInPeekMode ? 0 : Silica.Theme.itemSizeMedium) + Silica.Theme.paddingLarge
        width: Math.max(0, Math.min(implicitWidth, list.width - 2 * Silica.Theme.horizontalPageMargin))
        visible: !hub.overlayOpen && list.count > 0 && !list.atYBeginning
        text: qsTr("Newest notifications")
        onClicked: {
            list.cancelFlick();
            list.atTop = true;
            list.currentIndex = 0;
            list.positionViewAtBeginning();
            list.forceActiveFocus(Qt.OtherFocusReason);
        }
    }

    WeatherSheet {
        id: weatherSheet

        wallpaper: ambience.wallpaper
        lightAmbience: ambience.light
        width: parent.width
        height: parent.height
    }

    HubTaskCapture {
        id: taskCapture
        objectName: "hubTaskCapture"
        anchors.fill: parent
        wallpaper: ambience.wallpaper
        lightAmbience: ambience.light
    }

    // ── Helpers ─────────────────────────────────────────────
    // Emoji, flags, variation selectors, ZWJ, symbols and punctuation give
    // no initial. V4 has no \p{L}, and its Array.from splits surrogates.
    function isSymbol(cp) {
        return (cp < 0x80 && !/[A-Za-z0-9]/.test(String.fromCodePoint(cp))) || (cp >= 0x2000 && cp <= 0x2BFF) || (cp >= 0x3000 && cp <= 0x303F) || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x1F000 && cp <= 0x1FAFF) || (cp >= 0xE0000 && cp <= 0xE007F);
    }

    function initialsOf(word) {
        const out = [];
        for (let i = 0; i < word.length; ) {
            const cp = word.codePointAt(i);
            const ch = String.fromCodePoint(cp);
            if (!hub.isSymbol(cp))
                out.push(ch.toUpperCase());
            i += ch.length;
        }
        return out;
    }

    function monogramFor(name, appId) {
        // A bare number has no initials: the person glyph, as phones show it.
        if (appId === "phone" || appId === "call" || /^[+\d\s().#*-]+$/.test(name || ""))
            return "";
        const parts = (name || "").split(/\s+/).map(p => hub.initialsOf(p)).filter(p => p.length > 0);
        if (parts.length === 0)
            return "·";
        if (parts.length === 1)
            return parts[0].slice(0, 2).join("");
        return parts[0][0] + parts[parts.length - 1][0];
    }

    // Source labels stay reactive when a registry reload keeps the same count.
    function accountFor(rawAppId) {
        const raw = String(rawAppId || "");
        const source = sources.find(s => s.app === raw);
        return source ? source.label : sourceLabel(raw, "");
    }

    function sourceLabel(rawAppId, senderName) {
        const raw = String(rawAppId || "");
        const desktop = raw.replace(/\.desktop$/, "");
        const candidates = [desktop, desktop.replace(/^waydroid\./, "deckard."), "deckard." + desktop];
        if (AppModel.count > 0) {
            for (const id of candidates) {
                const name = AppModel.findById(id).name;
                if (name)
                    return name;
            }
        }
        if (senderName)
            return senderName;
        if (!desktop)
            return qsTr("System");
        // History can outlive its app. Never expose a reverse-domain package id.
        const shortName = /^[\w-]+(?:\.[\w-]+)+$/.test(desktop) ? desktop.split(".").pop() : desktop;
        const words = shortName.replace(/[_-]+/g, " ");
        return words.charAt(0).toUpperCase() + words.slice(1);
    }

    // An event's "HH:mm" in the 12/24-hour setting.
    function agendaTime(time) {
        const m = /^(\d{1,2}):(\d{2})$/.exec(time || "");
        if (!m)
            return time || "";
        const d = new Date();
        d.setHours(Number(m[1]), Number(m[2]), 0, 0);
        return Clock.format(d, SettingsManagerCpp.timeFormat);
    }

    function relativeTime(ts) {
        if (!ts)
            return "";
        const diff = refreshedAt - ts;
        if (diff < 60 * 1000)
            //: Age of a notification under a minute
            return qsTr("now");
        if (diff < 60 * 60 * 1000)
            //: Age of a notification in minutes, e.g. 5m
            return qsTr("%1m").arg(Math.floor(diff / 60 / 1000));
        if (diff < 24 * 60 * 60 * 1000)
            //: Age of a notification in hours, e.g. 3h
            return qsTr("%1h").arg(Math.floor(diff / 60 / 60 / 1000));
        if (diff < 7 * 24 * 60 * 60 * 1000)
            //: Age of a notification in days, e.g. 2d
            return qsTr("%1d").arg(Math.floor(diff / 24 / 60 / 60 / 1000));
        return new Date(ts).toLocaleDateString();
    }
}
