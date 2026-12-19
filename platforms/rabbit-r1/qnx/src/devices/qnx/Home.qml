import QtQuick
import "Alarms.js" as Schedule
import "storage/rn/createMMKV.mjs" as Storage
import "storage/rn/platform.mjs" as StoragePlatform
import QtQuick.Window
import "browser" as Web
import "../../shell/qml/core/FoldLayout.js" as Fold
import "../../apps/gallery/GalleryModel.js" as Gallery
import "../../shell/qml/ui" as Chrome
import "../../shell/qml/components" as Shell
import "../../shell/qml/core/Clock.js" as Time
import "../../shell/qml/core/LauncherGrid.js" as GridLogic
import "../../apps/calculator" as MathApp
import "../../apps/calendar/CalendarLogic.js" as Dates
import "../../apps/notes/NotesStore.js" as Notes

Window {
    id: root
    width: 480
    height: 640
    minimumWidth: 340
    minimumHeight: 360
    visible: true
    readonly property bool typingTurn: Fold.rotateForTyping(true, keyboard.visible, width, height)
    property double selectionUntil: -1
    function touchActivity() {
        homeClick.stop();
        cameraClick.stop();
        selectionUntil = -1;
        if (tileLoader.item)
            tileLoader.item.cursor = -1;
        if (!locked && !(powerState & 15))
            autoLock.restartIfEnabled();
    }
    function dial(step) {
        if (powerState & 15)
            return;
        if (alertShown) {
            if (!step)
                alertShown = false;
            return;
        }
        if (locked) {
            if (!step)
                locked = false;
            return;
        }
        autoLock.restartIfEnabled();
        if (step)
            homeClick.stop();
        if (quickOpen) {
            if (!step)
                quickOpen = false;
            else
                setVolume(volume + (reverse ? -step : step) * 5);
            return;
        }
        if (page === "Clock" && clockView === 3 && alarmsView.item) {
            if (step)
                alarmsView.item.step(reverse ? -step : step);
            else
                alarmsView.item.select();
            return;
        }
        if (page === "Settings" && settingsView.item && settingsView.item.statusOpen) {
            if (!step)
                settingsView.item.statusOpen = false;
            return;
        }
        if (page === "Settings" && settingsView.item && settingsView.item.networks) {
            if (step)
                settingsView.item.moveNetwork(reverse ? -step : step);
            else
                settingsView.item.networks = false;
            return;
        }
        if (step && page === "Browser" && browserView.item && browserView.item.preview) {
            browserView.item.wheel(reverse ? -step : step);
            return;
        }
        if (keyboard.visible && step) {
            board.cursor(root, reverse ? step < 0 : step > 0);
            return;
        }
        if (page === "Browser" && browserView.item) {
            if (step)
                browserView.item.wheel(reverse ? -step : step);
            else
                browserView.item.select();
            return;
        }
        if (step === 0) {
            if (page === "") {
                if (board.monotonic() < selectionUntil) {
                    selectionUntil = -1;
                    wheel.activated();
                } else {
                    homeClick.count = homeClick.running ? homeClick.count + 1 : 1;
                    if (homeClick.count === 3)
                        homeClick.finish();
                    else
                        homeClick.restart();
                }
            } else if (page === "Camera") {
                if (cameraClick.running) {
                    cameraClick.stop();
                    goHome();
                } else
                    cameraClick.start();
            } else if (editing)
                saveNote();
            else
                open("");
        } else if (page === "Camera") {
            if (cameraReady && !exposing && !cameraClick.running)
                frontCamera = (reverse ? -step : step) > 0;
        } else if (page === "") {
            selectionUntil = board.monotonic() + 5000;
            wheel.stepped(reverse ? -step : step);
        }
    }
    title: "Marathon"
    color: "#06121f"
    readonly property var apps: ["Notes", "Calendar", "Calculator", "Clock", "Settings", "Camera", "Gallery", "Browser"].concat(board.hasTerminal ? ["Terminal"] : [])
    property var photos: []
    property int preview: 0
    property int clockView: 0
    property bool alertShown: false
    property bool alarmRinging: false
    property bool timerRinging: false
    readonly property var alarms: dataStore && Array.isArray(dataStore.alarms) && dataStore.alarms.length <= 16 && dataStore.alarms.every(Schedule.valid) ? dataStore.alarms : []
    readonly property double snooze: dataStore && Number.isSafeInteger(dataStore.snooze) && dataStore.snooze > 0 && dataStore.snooze < 8640000000000000 ? dataStore.snooze : 0
    readonly property double nextAlarm: Schedule.nextTime(alarms, snooze)
    property double delivered: 0
    function storeAlarms(rows) {
        if (rows.length > 16 || !rows.every(Schedule.valid))
            return false;
        const ok = commit({
            alarms: rows
        });
        if (ok)
            delivered = 0;
        return ok;
    }
    function checkAlarms(at) {
        const due = nextAlarm;
        const ms = at.getTime();
        if (!clockSet || !due || due > ms || delivered === due)
            return;
        const result = Schedule.advance(alarms, at);
        const expired = snooze > 0 && snooze <= ms;
        const ring = result.fired.length || (expired && ms - snooze < 120000);
        if (!commit({
            alarms: result.rows,
            snooze: expired ? 0 : snooze
        }))
            delivered = due;
        if (ring) {
            alarmRinging = true;
            alertShown = true;
        }
    }
    function snoozeAlarm() {
        if (alarmRinging && commit({
            snooze: now.getTime() + 9 * 60000
        }))
            alertShown = false;
    }
    readonly property Item browserDocument: !locked && !quickOpen && !typingTurn && browserView.item ? browserView.item.documentView : null
    readonly property bool pageScrolling: !locked && !quickOpen && !!browserView.item && browserView.item.scrolling
    readonly property bool fastClock: stopwatch.live || countdown.live
    property bool frontCamera: false
    property bool cameraReady: false
    property bool exposing: false
    Timer {
        interval: 1000
        repeat: true
        running: root.page === "Camera" && !root.locked && !root.exposing
        onTriggered: root.cameraReady = board.cameraAvailable()
    }
    Timer {
        running: root.exposing
        interval: 80
        repeat: true
        onTriggered: {
            const id = board.readPhoto();
            if (!id)
                return;
            root.exposing = false;
            if (root.page !== "Camera")
                board.releaseCamera();
            if (id > 0) {
                root.photos = [
                    {
                        id: id,
                        path: "image://roll/" + id,
                        album: "Camera",
                        timestamp: root.now.getTime()
                    }
                ].concat(root.photos);
                if (root.page === "Camera") {
                    root.open("Gallery");
                    root.preview = id;
                }
            } else {
                root.notice = "Photo could not be saved";
                clearNotice.restart();
            }
        }
    }
    property string notice: ""
    Timer {
        id: clearNotice
        interval: 1600
        onTriggered: root.notice = ""
    }
    function saveScreen() {
        const n = board.screenshot(root);
        if (n)
            photos = [
                {
                    id: n,
                    path: "image://roll/" + n,
                    album: "Screenshots",
                    timestamp: now.getTime()
                }
            ].concat(photos);
        notice = n ? "Saved to Gallery" : "Gallery full. Remove an image first.";
        clearNotice.restart();
    }
    property string page: ""
    property var browserSession: null
    property var browserDrafts: ({})
    readonly property bool browserOpen: page === "Browser"
    readonly property bool keyRepeating: keyboard.repeating
    function typeAddress(key) {
        if (keyboard.urlMode)
            keyboard.press(key);
    }
    property string browserAddress: ""
    property string browserTitle: ""
    property var openApps: []
    property bool appGrid: false
    readonly property bool showTiles: !page && !appGrid && openApps.length > 0
    function toggleHome() {
        if (locked || quickOpen || alertShown || (powerState & 15))
            return;
        if (page) {
            goHome();
            return;
        }
        if (!openApps.length)
            return;
        appGrid = !appGrid;
        selectionUntil = -1;
        homeClick.stop();
    }
    readonly property var editor: notesView.item ? notesView.item.input : null
    readonly property var eventName: calendarView.item ? calendarView.item.input : null
    readonly property var readout: calculatorView.item ? calculatorView.item.displayItem : null
    property string draft: ""
    function dismiss(name) {
        if (name === "Browser") {
            browserSession = null;
            browserDrafts = ({});
            browserAddress = "";
            browserTitle = "";
        }
        if (name === "Calculator") {
            calc.clear();
            calc.undoStack = [];
            calc.lastAnswer = 0;
        }
        if (name === "Camera") {
            cameraClick.stop();
            exposing = false;
            board.releaseCamera();
            cameraReady = false;
        }
        selectionUntil = -1;
        openApps = openApps.filter(entry => entry !== name);
        if (!openApps.length)
            appGrid = false;
    }
    function dismissAll() {
        // Release the two apps with resources outside their view. Other views
        // were unloaded when they left the foreground. Timers live in the shell.
        for (const name of ["Calculator", "Camera", "Browser"])
            if (openApps.includes(name))
                dismiss(name);
        openApps = [];
        appGrid = false;
        selectionUntil = -1;
    }
    function goHome() {
        if (!locked && !alertShown && !(powerState & 15) && page)
            open("");
    }
    property int selection: 0
    property bool quickOpen: false
    property int volume: 35
    property int unmuted: 35
    property int audioState: 0
    property bool volumeDirty: false
    function setVolume(next) {
        next = Math.min(100, Math.max(0, Math.round(next)));
        if (volume === next)
            return;
        volume = next;
        if (next)
            unmuted = next;
        volumeDirty = true;
        saveVolume.restart();
        if (!next || audioState === 2)
            board.sound(0, 0);
    }
    function flushVolume() {
        if (volumeDirty && commit({
            volume: volume,
            unmuted: unmuted
        }))
            volumeDirty = false;
    }
    Timer {
        id: saveVolume
        interval: 450
        onTriggered: root.flushVolume()
    }
    Timer {
        interval: 350
        running: root.quickOpen || root.alertShown
        repeat: true
        onTriggered: root.audioState = board.soundStatus()
    }
    onQuickOpenChanged: {
        if (quickOpen)
            audioState = board.soundStatus();
        else {
            if (!alertShown)
                board.sound(0, 0);
            flushVolume();
        }
    }
    function showQuick() {
        if (!locked && !alertShown && !(powerState & 15))
            quickOpen = true;
    }
    property bool locked: true
    onLockedChanged: {
        if (locked) {
            quickOpen = false;
            // Drop any pending result before it can reach the Gallery.
            // The worker retains its DMA buffer until capture has ended.
            if (exposing || page === "Camera") {
                exposing = false;
                board.releaseCamera();
                cameraReady = false;
            }
        } else if (page === "Camera") {
            cameraReady = board.cameraAvailable();
        }
        touchActivity();
    }
    onPowerStateChanged: if (powerState & 15) {
        homeClick.stop();
        cameraClick.stop();
    }
    onAlertShownChanged: {
        if (alertShown) {
            homeClick.stop();
            cameraClick.stop();
            audioState = board.soundStatus();
            if (volume && !board.sound(2, volume))
                audioState = 0;
        } else {
            board.sound(0, 0);
            alarmRinging = false;
            timerRinging = false;
            autoLock.restartIfEnabled();
        }
    }
    onDelayIndexChanged: autoLock.restartIfEnabled()
    readonly property var shortcuts: ["Camera", "Gallery", "Notes", "Clock", "Settings", "Lock"]
    property int doubleChoice: 0
    property int tripleChoice: 1
    property bool dockedMode: false
    readonly property int effectiveDelay: dockedMode && cable === 2 ? 4 : delayIndex
    Timer {
        id: cameraClick
        interval: 340
        onTriggered: root.shutter()
    }
    onPageChanged: cameraClick.stop()
    function shutter() {
        if (locked || quickOpen || alertShown || (powerState & 15) || page !== "Camera" || !cameraReady || exposing || photos.length >= 4)
            return;
        exposing = board.takePhoto(frontCamera);
        if (!exposing) {
            notice = "Camera busy";
            clearNotice.restart();
        }
    }
    Timer {
        id: homeClick
        property int count: 0
        interval: 340
        function finish() {
            stop();
            if (root.page || root.quickOpen || root.alertShown || root.locked || (root.powerState & 15))
                return;
            const target = count === 1 ? "Lock" : root.shortcuts[count === 2 ? root.doubleChoice : root.tripleChoice];
            if (target === "Lock")
                root.locked = true;
            else
                root.open(target);
        }
        onTriggered: finish()
    }
    // The board dims the panel. This independent deadline uses only events
    // delivered to Marathon and remains valid when the wall clock changes.
    Timer {
        id: autoLock
        readonly property bool eligible: !root.locked && !root.alertShown && !(root.powerState & 15) && root.effectiveDelay !== 4
        interval: [60000, 15000, 30000, 120000, 60000][root.delayIndex]
        function restartIfEnabled() {
            if (eligible)
                restart();
            else
                stop();
        }
        onEligibleChanged: restartIfEnabled()
        onTriggered: if (eligible)
            root.locked = true
    }
    property int powerState: 0
    readonly property bool panelIdle: (powerState & 8192) !== 0
    onPanelIdleChanged: if (panelIdle)
        locked = true
    property bool showPower: false
    property bool onlineTime: false
    property int wifiState: 0
    readonly property string wifiLabel: ["Wi-Fi status unavailable", "Wi-Fi hardware unavailable", "Wi-Fi is off", "Wi-Fi waiting for a connection", "Wi-Fi has an IP address"][wifiState]
    property bool systemTime: new Date().getFullYear() >= 2026
    property bool reverse: false
    property int batteryMv: 0
    property int cable: 0
    property int delayIndex: 0
    property bool clockSet: new Date().getFullYear() >= 2026
    property double offset: clockSet ? 0 : new Date(2026, 11, 17, 8, 9).getTime() - Date.now()
    property date now: new Date(Date.now() + offset)
    property date day: new Date(now.getTime())
    function adjust(unit, amount) {
        const d = new Date(now.getTime());
        if (unit === 0)
            d.setFullYear(d.getFullYear() + amount);
        if (unit === 1)
            d.setMonth(d.getMonth() + amount);
        if (unit === 2)
            d.setDate(d.getDate() + amount);
        if (unit === 3)
            d.setHours(d.getHours() + amount);
        if (unit === 4)
            d.setMinutes(d.getMinutes() + amount);
        offset = d.getTime() - Date.now();
        now = d;
        day = new Date(d.getTime());
        clockSet = true;
    }
    property var dataStore: null
    property string error: ""
    property int noteId: 0
    property bool editing: false
    readonly property color mint: "#52e8c5"
    readonly property bool twelveHour: !dataStore || dataStore.format === "12h"
    function formatTime(d) {
        return twelveHour ? Qt.formatTime(d, "h:mm AP") : Time.format(d, "24h");
    }
    readonly property string timeText: formatTime(now)
    property var storage: null
    function load() {
        try {
            const s = JSON.parse(storage.getString("state"));
            if (s.version !== 1 || !Array.isArray(s.notes) || !Array.isArray(s.events) || !["12h", "24h"].includes(s.format) || !Number.isSafeInteger(s.nextId) || !s.notes.every(n => n && Number.isSafeInteger(n.id) && n.id > 0 && typeof n.content === "string") || s.nextId < Notes.nextId(s.notes) || !s.events.every(e => e && Notes.isDueDate(e.date) && typeof e.title === "string"))
                throw Error("Invalid store");
            dataStore = s;
            if (Number.isInteger(s.volume) && s.volume >= 0 && s.volume <= 100)
                volume = s.volume;
            if (Number.isInteger(s.unmuted) && s.unmuted > 0 && s.unmuted <= 100)
                unmuted = s.unmuted;
            if (typeof s.reverse === "boolean")
                reverse = s.reverse;
            if (typeof s.dockedMode === "boolean")
                dockedMode = s.dockedMode;
            if (Number.isInteger(s.delayIndex) && s.delayIndex >= 0 && s.delayIndex < 5)
                delayIndex = s.delayIndex;
            if (Number.isInteger(s.doubleChoice) && s.doubleChoice >= 0 && s.doubleChoice < shortcuts.length)
                doubleChoice = s.doubleChoice;
            if (Number.isInteger(s.tripleChoice) && s.tripleChoice >= 0 && s.tripleChoice < shortcuts.length)
                tripleChoice = s.tripleChoice;
        } catch (e) {
            dataStore = null;
            error = "Storage unavailable. Existing data has been preserved.";
        }
    }
    function commit(change) {
        if (!dataStore)
            return false;
        const next = Object.assign({}, dataStore, change);
        if (!storage.set("state", JSON.stringify(next))) {
            error = "Could not save. Check free space and permissions.";
            return false;
        }
        dataStore = next;
        error = "";
        return true;
    }
    function saveNote() {
        if (!editing)
            return true;
        const s = dataStore;
        if (!noteId && !editor.text.trim()) {
            editing = false;
            return true;
        }
        const rows = noteId ? Notes.update(s.notes, noteId, editor.text, Date.now()) : Notes.create(s.notes, editor.text, Date.now(), s.nextId);
        if (!commit({
            notes: rows,
            nextId: Math.max(s.nextId, Notes.nextId(rows))
        }))
            return false;
        editing = false;
        return true;
    }
    function edit(note) {
        noteId = note ? note.id : 0;
        editor.text = note ? Notes.text(note) : "";
        editing = true;
        editor.forceActiveFocus();
    }
    function open(name) {
        if (locked)
            return;
        if (name && !apps.includes(name))
            return;
        if (!saveNote())
            return;
        if (name === "Terminal") {
            if (!board.terminal())
                error = "Terminal could not start.";
            return;
        }
        selectionUntil = -1;
        if (name)
            openApps = [name].concat(openApps.filter(x => x !== name));
        if (page === "Calendar" && eventName)
            draft = eventName.text;
        if (browserView.item && name !== "Browser")
            browserView.item.suspend();
        if (page === "Camera" && !exposing)
            board.releaseCamera();
        preview = 0;
        if (name === "Camera") {
            frontCamera = false;
            cameraReady = board.cameraAvailable();
        }
        if (name === "Clock")
            clockView = 0;
        page = name;
        appGrid = false;
        canvas.forceActiveFocus();
        if (browserView.item) {
            browserView.item.forceActiveFocus();
            browserView.item.resumeInput();
        }
    }
    function addEvent(title) {
        if (!dataStore || !title.trim())
            return false;
        const e = {
            date: Dates.dateKey(day),
            title: title.trim(),
            allDay: true,
            time: "00:00"
        };
        return commit({
            events: dataStore.events.concat([e])
        });
    }
    Component.onCompleted: {
        StoragePlatform.bind(board);
        try {
            storage = Storage.createMMKV({
                id: "marathon.shell",
                compareBeforeSet: true
            });
        } catch (e) {
            storage = null;
        }
        load();
        photos = board.savedPhotos();
    }
    onClosing: close => {
        flushVolume();
        if (!saveNote())
            close.accepted = false;
    }
    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: {
            const next = new Date();
            if (next.getFullYear() >= 2026 && (!root.systemTime || (root.onlineTime && root.offset !== 0))) {
                root.offset = 0;
                root.clockSet = true;
                root.systemTime = true;
                root.day = next;
            }
            root.now = new Date(Date.now() + root.offset);
            root.checkAlarms(root.now);
        }
    }
    MathApp.Calculator {
        id: calc
    }
    readonly property string equation: {
        if (calc.errorText)
            return calc.errorText;
        if (calc.currentOperator)
            return calc.expressionText + (calc.newNumber ? "" : " " + calc.displayText);
        if (calc.newNumber && calc.lastExpression && calc.lastResult === "= " + calc.displayText)
            return calc.lastExpression + " " + calc.lastResult;
        return calc.displayText;
    }
    Shell.WheelNavigation {
        id: wheel
        enabled: !root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15) && !root.page
        onStepped: direction => {
            if (tileLoader.item) {
                tileLoader.item.step(direction);
                return;
            }
            const i = GridLogic.wheelIndex(0, root.selection, root.apps.length, root.apps.length, direction);
            if (i >= 0)
                root.selection = i;
        }
        onActivated: tileLoader.item ? tileLoader.item.activate() : root.open(root.apps[root.selection])
    }
    Shortcut {
        sequence: "Esc"
        enabled: !root.locked
        onActivated: browserView.item ? browserView.item.back() : root.editing ? root.saveNote() : root.open("")
    }
    Shortcut {
        sequence: "Ctrl+S"
        enabled: !root.locked && root.editing
        onActivated: root.saveNote()
    }
    property bool repaintPhase: false
    Rectangle {
        anchors.fill: parent
        color: root.repaintPhase ? "#06121e" : "#06121f"
    }
    FontLoader {
        id: statusFont
        source: "../../shell/qml/ui/fonts/Phosphor-Bold.ttf"
    }
    Shell.MarathonStatusBarContent {
        id: statusBar
        objectName: "marathonStatusBar"
        z: 101
        width: parent.width
        height: 34
        visible: !root.alertShown && ((root.powerState & 15) !== 0 || root.locked || root.quickOpen || (!root.browserOpen && !root.typingTurn))
        // This host draws the status area over its fixed dark backdrop.
        leftColor: "white"
        centerColor: leftColor
        rightColor: leftColor
        padding: 6
        iconFamily: statusFont.name
        timeString: root.clockSet ? root.timeText : "Set clock"
        isOnLockScreen: root.locked
        isLocked: root.locked
        isPluggedIn: root.cable === 2
        // The R1 reports millivolts, not a calibrated state of charge.
        // A link with an IP address has no signal-strength measurement yet.
        unavailableBatteryLabel: isPluggedIn ? "" : "–"
        wifiUnavailableLabel: root.wifiState < 2 ? root.wifiLabel : ""
        isWifiOn: root.wifiState >= 3
        wifiConnected: root.wifiState === 4
        TapHandler {
            enabled: !root.locked && !root.quickOpen && !(root.powerState & 15)
            onTapped: point => {
                if (Math.abs(point.position.x - statusBar.width / 2) <= 68)
                    root.open("Clock");
                else
                    root.quickOpen = true;
            }
        }
    }
    Item {
        id: canvas
        visible: !root.quickOpen && !root.locked
        anchors.centerIn: parent
        width: (root.typingTurn ? root.height : root.width) - 32
        height: (root.typingTurn ? root.width : root.height) - 32
        rotation: root.typingTurn ? -90 : 0
        // Home and tile controls belong to navigation, below the status area.
        Action {
            id: navigationButton
            visible: !root.browserOpen && (!!root.page || root.openApps.length > 0)
            readonly property bool onGrid: !root.page && !root.showTiles
            x: onGrid ? (parent.width - width) / 2 : 0
            y: onGrid ? parent.height - height : 17
            height: 40
            z: 1
            label: root.page ? "Home" : root.showTiles ? "Apps" : "Tiles"
            primary: !!tileLoader.item && tileLoader.item.appsSelected
            onClicked: root.toggleHome()
        }
        Text {
            visible: !!root.page && !root.browserOpen
            anchors.horizontalCenter: parent.horizontalCenter
            y: 17
            height: 40
            width: parent.width - 174
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: root.page
            color: "white"
            font.pixelSize: root.width < 410 ? 17 : 20
            font.weight: Font.DemiBold
        }
        Action {
            y: 17
            width: 78
            height: 40
            anchors.right: parent.right
            label: "Snap"
            Accessible.name: "Save screenshot to Gallery"
            visible: !!root.page && !root.browserOpen && root.page !== "Camera" && root.page !== "Gallery"
            onClicked: root.saveScreen()
        }
        Action {
            id: closeAll
            visible: root.showTiles
            anchors.right: parent.right
            y: 17
            width: 110
            height: 40
            label: "Close all"
            useTapHandler: false
            onClicked: root.dismissAll()
            MouseArea {
                anchors.fill: parent
                onClicked: parent.clicked()
            }
        }
        Item {
            id: body
            anchors.fill: parent
            anchors.topMargin: root.browserOpen ? -16 : grid.visible ? 24 : 60
            anchors.leftMargin: root.browserOpen ? -16 : 0
            anchors.rightMargin: root.browserOpen ? -16 : 0
            anchors.bottomMargin: (grid.visible && navigationButton.visible ? 48 : 0) + (root.error ? 42 : 0) + (keyboard.visible ? keyboard.height + 6 : root.browserOpen ? -16 : 0)
            Grid {
                id: grid
                visible: !root.page && !root.showTiles
                anchors.centerIn: parent
                columns: 3
                Repeater {
                    model: grid.visible ? root.apps : []
                    delegate: Item {
                        required property string modelData
                        required property int index
                        width: Math.floor(body.width / grid.columns)
                        height: Math.min(166, Math.floor(body.height / Math.ceil(root.apps.length / grid.columns)))
                        Chrome.MFocusPlate {
                            anchors.fill: parent
                            anchors.margins: 3
                            accent: root.mint
                            corner: 20
                            stroke: 2
                            visible: !root.page && parent.index === root.selection
                        }
                        Image {
                            id: icon
                            width: Math.min(76, parent.height * 0.54)
                            height: width
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: (parent.height - height - 24) / 2
                            source: "../../apps/" + parent.modelData.toLowerCase() + "/assets/icon.svg"
                            sourceSize: Qt.size(100, 100)
                        }
                        Text {
                            anchors.top: icon.bottom
                            anchors.topMargin: 5
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: parent.modelData === "Browser" ? "Shuri Browser" : parent.modelData
                            font.pixelSize: 15
                            color: "white"
                        }
                        TapHandler {
                            gesturePolicy: TapHandler.WithinBounds
                            onTapped: {
                                root.selection = parent.index;
                                root.open(parent.modelData);
                            }
                        }
                    }
                }
            }
            Loader {
                id: tileLoader
                anchors.fill: parent
                active: root.showTiles && !root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15)
                sourceComponent: TaskTiles {
                    shell: root
                    calculator: calc
                    timer: countdown
                }
            }
            Loader {
                id: browserView
                anchors.fill: parent
                active: root.page === "Browser"
                sourceComponent: Web.Browser {
                    shell: root
                }
            }
            Loader {
                id: notesView
                anchors.fill: parent
                active: root.page === "Notes"
                sourceComponent: Item {
                    property alias input: editor
                    anchors.fill: parent
                    visible: root.page === "Notes" && !!root.dataStore
                    Action {
                        id: noteAction
                        label: root.editing ? "Save" : "New note"
                        primary: true
                        onClicked: root.editing ? root.saveNote() : root.edit(null)
                    }
                    ListView {
                        anchors.fill: parent
                        anchors.topMargin: 50
                        clip: true
                        visible: !root.editing
                        model: root.dataStore ? Notes.sorted(root.dataStore.notes) : []
                        delegate: Text {
                            required property var modelData
                            width: ListView.view.width
                            height: 48
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                            color: "white"
                            textFormat: Text.PlainText
                            text: Notes.titleOf(modelData.content) || "Untitled"
                            font.pixelSize: 19
                            TapHandler {
                                gesturePolicy: TapHandler.WithinBounds
                                onTapped: root.edit(parent.modelData)
                            }
                        }
                    }
                    Flickable {
                        id: scroll
                        visible: root.editing
                        anchors.fill: parent
                        anchors.topMargin: 52
                        clip: true
                        contentHeight: editor.height
                        TextEdit {
                            id: editor
                            width: scroll.width
                            height: Math.max(scroll.height, contentHeight)
                            color: "white"
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: 19
                            selectByMouse: true
                            onCursorRectangleChanged: {
                                const r = cursorRectangle;
                                if (r.y < scroll.contentY)
                                    scroll.contentY = r.y;
                                else if (r.y + r.height > scroll.contentY + scroll.height)
                                    scroll.contentY = r.y + r.height - scroll.height;
                            }
                        }
                    }
                }
            }
            Loader {
                id: calendarView
                anchors.fill: parent
                active: root.page === "Calendar"
                sourceComponent: Item {
                    property alias input: eventName
                    anchors.fill: parent
                    visible: root.page === "Calendar" && !!root.dataStore
                    Action {
                        label: "Prev"
                        onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() - 1)
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 10
                        color: "white"
                        text: Qt.formatDate(root.day, "ddd, d MMM yyyy")
                        font.pixelSize: 16
                    }
                    Action {
                        anchors.right: parent.right
                        label: "Next"
                        onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() + 1)
                    }
                    Rectangle {
                        y: 54
                        width: parent.width - 82
                        height: 42
                        radius: 10
                        color: "#233849"
                        TextInput {
                            id: eventName
                            text: root.draft
                            anchors.fill: parent
                            anchors.margins: 10
                            clip: true
                            color: "white"
                            font.pixelSize: 17
                            maximumLength: 256
                            onAccepted: add.clicked()
                            Text {
                                visible: !eventName.text
                                text: "All-day event"
                                color: "#b9cce4"
                                font: parent.font
                            }
                        }
                    }
                    Action {
                        id: add
                        anchors.right: parent.right
                        y: 54
                        label: "Add"
                        primary: true
                        onClicked: if (root.addEvent(eventName.text)) {
                            eventName.clear();
                            canvas.forceActiveFocus();
                        }
                    }
                    ListView {
                        anchors.fill: parent
                        anchors.topMargin: 110
                        clip: true
                        model: root.dataStore ? Dates.eventsOn(root.dataStore.events, root.day) : []
                        delegate: Text {
                            required property var modelData
                            width: ListView.view.width
                            height: 42
                            color: "white"
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: modelData.title
                            font.pixelSize: 18
                        }
                    }
                }
            }
            Loader {
                id: calculatorView
                anchors.fill: parent
                active: root.page === "Calculator"
                sourceComponent: Item {
                    property alias displayItem: readout
                    anchors.fill: parent
                    visible: root.page === "Calculator"
                    Text {
                        id: readout
                        anchors.right: parent.right
                        text: root.equation
                        textFormat: Text.PlainText
                        height: 48
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 16
                        color: "white"
                        font.pixelSize: 34
                        width: parent.width
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                    }
                    Grid {
                        y: 52
                        columns: 4
                        spacing: 5
                        Repeater {
                            model: ["C", "⌫", "%", "÷", "7", "8", "9", "×", "4", "5", "6", "−", "1", "2", "3", "+", "+/−", "0", ".", "="]
                            Action {
                                required property string modelData
                                width: (body.width - 15) / 4
                                height: (body.height - 72) / 5
                                label: modelData
                                primary: label === "="
                                onClicked: calc.press(label)
                            }
                        }
                    }
                }
            }
            Loader {
                id: clockViewLoader
                anchors.fill: parent
                active: root.page === "Clock"
                sourceComponent: Column {
                    visible: root.page === "Clock" && root.clockView === 0
                    width: parent.width
                    spacing: 10
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.timeText
                        color: "white"
                        font.pixelSize: 56
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Qt.formatDate(root.now, "dddd, d MMMM yyyy")
                        color: root.mint
                        font.pixelSize: 19
                    }
                    Text {
                        text: root.clockSet ? "Adjust session time" : "Set the date and local time"
                        color: "#b9cce4"
                        font.pixelSize: 17
                    }
                    Row {
                        spacing: 6
                        Repeater {
                            model: ["Year", "Month", "Day", "Hour", "Min"]
                            Column {
                                required property int index
                                required property string modelData
                                spacing: 12
                                width: 84
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: parent.modelData
                                    color: "white"
                                    font.pixelSize: 16
                                }
                                Action {
                                    width: 84
                                    height: 58
                                    label: "+"
                                    onClicked: root.adjust(parent.index, 1)
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: parent.index === 3 && root.twelveHour ? Qt.formatTime(root.now, "h AP") : Qt.formatDateTime(root.now, ["yyyy", "MM", "dd", "HH", "mm"][parent.index])
                                    color: root.mint
                                    font.pixelSize: 21
                                }
                                Action {
                                    width: 84
                                    height: 58
                                    label: "−"
                                    onClicked: root.adjust(parent.index, -1)
                                }
                            }
                        }
                    }
                    Action {
                        width: parent.width
                        height: 52
                        label: "Use this time"
                        primary: true
                        onClicked: {
                            root.adjust(4, 0);
                            root.open("");
                        }
                    }
                    Text {
                        text: root.onlineTime ? "Time synced over the network" : root.systemTime && root.offset === 0 ? "Using the device clock" : "Waiting for network time"
                        color: "#b9cce4"
                        font.pixelSize: 16
                    }
                    Row {
                        spacing: 10
                        Action {
                            width: 142
                            height: 52
                            label: root.nextAlarm ? "Alarms  •" : "Alarms"
                            onClicked: root.clockView = 3
                        }
                        Action {
                            width: 144
                            height: 52
                            label: stopwatch.ticking ? "Stopwatch  •" : "Stopwatch"
                            onClicked: root.clockView = 1
                        }
                        Action {
                            width: 142
                            height: 52
                            label: countdown.ticking ? "Timer  •" : "Timer"
                            onClicked: root.clockView = 2
                        }
                    }
                }
            }
            Loader {
                id: alarmsView
                anchors.fill: parent
                active: root.page === "Clock" && root.clockView === 3
                sourceComponent: Alarms {
                    shell: root
                }
            }
            Intervals {
                id: stopwatch
                width: parent.width
                visible: root.page === "Clock" && root.clockView === 1
                onBack: root.clockView = 0
            }
            Intervals {
                id: countdown
                countdown: true
                width: parent.width
                visible: root.page === "Clock" && root.clockView === 2
                onBack: root.clockView = 0
                onFinished: {
                    root.timerRinging = true;
                    root.alertShown = true;
                }
            }
            Loader {
                id: cameraView
                anchors.centerIn: parent
                active: root.page === "Camera"
                sourceComponent: Column {
                    visible: root.page === "Camera"
                    spacing: 22
                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 300
                        height: 86
                        Image {
                            visible: !root.cameraReady
                            anchors.centerIn: parent
                            width: 86
                            height: 86
                            source: "../../apps/camera/assets/icon.svg"
                        }
                        Row {
                            anchors.centerIn: parent
                            spacing: 10
                            visible: root.cameraReady
                            enabled: !root.exposing && !cameraClick.running
                            Action {
                                width: 128
                                height: 54
                                primary: !root.frontCamera
                                label: "Rear"
                                onClicked: root.frontCamera = false
                            }
                            Action {
                                width: 128
                                height: 54
                                primary: root.frontCamera
                                label: "Front"
                                onClicked: root.frontCamera = true
                            }
                        }
                    }
                    Text {
                        text: root.cameraReady ? (root.frontCamera ? "Front camera" : "Rear camera") : "Camera unavailable"
                        color: "white"
                        font.pixelSize: 25
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    Action {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: root.cameraReady
                        enabled: !root.exposing && root.photos.length < 4
                        label: root.exposing ? "Taking photo…" : root.photos.length >= 4 ? "Gallery full" : "Take photo"
                        onClicked: root.shutter()
                    }
                    Text {
                        visible: !root.cameraReady
                        text: "The camera service is offline."
                        color: "#b9cce4"
                        font.pixelSize: 17
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    Action {
                        anchors.horizontalCenter: parent.horizontalCenter
                        label: "Open Gallery"
                        primary: true
                        onClicked: root.open("Gallery")
                    }
                }
            }
            Loader {
                id: galleryView
                anchors.fill: parent
                active: root.page === "Gallery"
                sourceComponent: Item {
                    visible: root.page === "Gallery"
                    anchors.fill: parent
                    Column {
                        visible: !root.preview
                        width: parent.width
                        spacing: 14
                        Text {
                            color: root.mint
                            font.pixelSize: 20
                            text: "Images   ·   " + root.photos.length + " / 4"
                        }
                        Text {
                            color: "#b9cce4"
                            width: parent.width
                            wrapMode: Text.Wrap
                            font.pixelSize: 16
                            text: board.persistent ? "Tap Snap to save a screenshot." : "Images clear when the device restarts."
                        }
                        Grid {
                            columns: 2
                            spacing: 10
                            Repeater {
                                model: root.photos
                                Image {
                                    required property var modelData
                                    width: 210
                                    height: 199
                                    fillMode: Image.PreserveAspectFit
                                    cache: false
                                    source: modelData.path
                                    TapHandler {
                                        gesturePolicy: TapHandler.WithinBounds
                                        onTapped: root.preview = parent.modelData.id
                                    }
                                }
                            }
                        }
                    }
                    Image {
                        visible: root.preview > 0
                        anchors.fill: parent
                        anchors.bottomMargin: 66
                        fillMode: Image.PreserveAspectFit
                        cache: false
                        source: root.preview ? "image://roll/" + root.preview : ""
                    }
                    Row {
                        visible: root.preview > 0
                        anchors.bottom: parent.bottom
                        spacing: 12
                        Action {
                            label: "All images"
                            onClicked: root.preview = 0
                        }
                        Action {
                            label: "Remove"
                            onClicked: {
                                if (board.removePhoto(root.preview)) {
                                    root.preview = 0;
                                    root.photos = board.savedPhotos();
                                } else {
                                    root.notice = "Could not remove image";
                                    clearNotice.restart();
                                }
                            }
                        }
                    }
                }
            }
            Loader {
                id: settingsView
                anchors.fill: parent
                active: root.page === "Settings"
                sourceComponent: Column {
                    id: settingsColumn
                    property bool controls: false
                    property bool networks: false
                    property bool statusOpen: false
                    property var services: ({})
                    readonly property bool observing: statusOpen && visible && !root.locked && !root.quickOpen && !(root.powerState & 15)
                    onObservingChanged: services = observing ? board.deviceServices() : ({})
                    Timer {
                        interval: 2000
                        running: settingsColumn.observing
                        repeat: true
                        onTriggered: settingsColumn.services = board.deviceServices()
                    }
                    function moveNetwork(step) {
                        if (networkList.count)
                            networkList.currentIndex = Math.max(0, Math.min(networkList.count - 1, networkList.currentIndex + step));
                    }
                    visible: root.page === "Settings"
                    spacing: 10
                    Column {
                        width: parent.width
                        spacing: 7
                        visible: !settingsColumn.controls && !settingsColumn.networks && !settingsColumn.statusOpen
                        Row {
                            spacing: 12
                            Text {
                                width: 230
                                height: 40
                                verticalAlignment: Text.AlignVCenter
                                text: "Display and controls"
                                color: "white"
                                font.pixelSize: 20
                            }
                            Action {
                                width: 206
                                label: root.volume ? "Sound    " + root.volume + "%" : "Sound    Muted"
                                onClicked: root.showQuick()
                            }
                        }
                        Text {
                            text: ["Power status unavailable", "On battery", "Power connected"][root.cable] + (root.batteryMv ? "    " + root.batteryMv + " mV" : "")
                            color: "#b9cce4"
                            font.pixelSize: 16
                        }
                        Action {
                            width: parent.width
                            height: 50
                            label: "Date and time"
                            onClicked: root.open("Clock")
                        }
                        Action {
                            width: parent.width
                            height: 50
                            label: root.dataStore && root.dataStore.format === "12h" ? "Clock format    12 hour" : "Clock format    24 hour"
                            enabled: !!root.dataStore
                            onClicked: root.commit({
                                format: root.dataStore.format === "12h" ? "24h" : "12h"
                            })
                        }
                        Action {
                            width: parent.width
                            height: 50
                            label: "Wheel    " + (root.reverse ? "Reversed" : "Normal")
                            onClicked: {
                                if (root.commit({
                                    reverse: !root.reverse
                                }))
                                    root.reverse = root.dataStore.reverse;
                            }
                        }
                        Action {
                            width: parent.width
                            height: 50
                            label: "Lock after    " + ["1 minute", "15 seconds", "30 seconds", "2 minutes", "Never"][root.delayIndex]
                            onClicked: {
                                if (root.commit({
                                    delayIndex: (root.delayIndex + 1) % 5
                                }))
                                    root.delayIndex = root.dataStore.delayIndex;
                            }
                        }
                        Row {
                            spacing: 10
                            Action {
                                width: 219
                                height: 50
                                label: "Power"
                                onClicked: root.showPower = true
                            }
                            Action {
                                width: 219
                                height: 50
                                label: "Lock now"
                                onClicked: root.locked = true
                            }
                        }
                        Row {
                            spacing: 10
                            Action {
                                width: 219
                                height: 48
                                label: "Side button and dock"
                                onClicked: settingsColumn.controls = true
                            }
                            Action {
                                width: 219
                                height: 48
                                label: "Device status"
                                onClicked: settingsColumn.statusOpen = true
                            }
                        }
                        Action {
                            width: parent.width
                            height: 44
                            label: root.wifiLabel
                            onClicked: settingsColumn.networks = true
                        }
                        Text {
                            text: board.persistent ? "Saved on this device" : "Notes, photos and settings clear on restart."
                            color: "#b9cce4"
                            font.pixelSize: 16
                        }
                    }
                    Column {
                        visible: settingsColumn.statusOpen
                        width: parent.width
                        spacing: 12
                        Text {
                            text: "Device status"
                            color: "white"
                            font.pixelSize: 24
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: board.storageDetail
                            color: "#b9cce4"
                            font.pixelSize: 17
                        }
                        Text {
                            text: board.persistent ? "Gallery    " + root.photos.length + " of 4 saved" : "New changes may be lost on restart."
                            color: board.persistent ? "#b9cce4" : "#ffcb89"
                            font.pixelSize: 17
                        }
                        Repeater {
                            model: settingsColumn.observing ? [["Network time", root.onlineTime ? "Synced" : "Waiting"], ["Wi-Fi", ["Unknown", "Unavailable", "Off", "No address", "Has IP address"][root.wifiState]], ["Network scanner", settingsColumn.services.scan ? "Available" : "Unavailable"], ["Camera service", settingsColumn.services.camera ? "Available" : "Unavailable"], ["Sound service", ["Unavailable", "Ready", "Playing", "Stopped"][settingsColumn.services.sound || 0]], ["Battery", root.batteryMv ? root.batteryMv + " mV" : "No reading"], ["Power", ["Unknown", "On battery", "Connected"][root.cable]]] : []
                            delegate: Item {
                                required property var modelData
                                width: parent.width
                                height: 33
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: "white"
                                    font.pixelSize: 18
                                    text: modelData[0]
                                }
                                Text {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: "#b9cce4"
                                    font.pixelSize: 18
                                    text: modelData[1]
                                }
                            }
                        }
                        Action {
                            width: parent.width
                            height: 50
                            label: "Back to Settings"
                            onClicked: settingsColumn.statusOpen = false
                        }
                    }
                    Column {
                        id: wireless
                        visible: settingsColumn.networks
                        width: parent.width
                        spacing: 12
                        property bool available: false
                        property bool pending: false
                        property string message: ""
                        function release() {
                            board.releaseScan();
                            pending = false;
                            available = false;
                            networkList.model = [];
                            message = "";
                        }
                        function refresh() {
                            if (!pending) {
                                available = board.canScan();
                                return;
                            }
                            const result = board.scanResults();
                            if (!result.state)
                                return;
                            pending = false;
                            if (result.state < 0) {
                                message = "Scan failed. Try again.";
                                return;
                            }
                            networkList.model = result.rows;
                            networkList.currentIndex = result.rows.length ? 0 : -1;
                            message = result.rows.length ? "Nearby networks" : "No networks found";
                        }
                        function search() {
                            if (!available || pending)
                                return;
                            networkList.model = [];
                            pending = board.startScan();
                            message = pending ? "Searching…" : "Scanner busy";
                        }
                        readonly property bool watching: visible && !root.locked && !root.quickOpen
                        onWatchingChanged: if (watching)
                            refresh()
                        else
                            release()
                        Component.onDestruction: board.releaseScan()
                        Timer {
                            interval: wireless.pending ? 180 : 1100
                            running: wireless.watching
                            repeat: true
                            onTriggered: wireless.refresh()
                        }
                        Row {
                            spacing: 12
                            Action {
                                width: 218
                                height: 52
                                label: "Back to Settings"
                                onClicked: settingsColumn.networks = false
                            }
                            Action {
                                width: 218
                                height: 52
                                label: wireless.pending ? "Scanning…" : "Scan"
                                primary: enabled
                                enabled: wireless.available && !wireless.pending
                                opacity: enabled ? 1 : 0.45
                                onClicked: wireless.search()
                            }
                        }
                        Text {
                            text: root.wifiLabel
                            color: "white"
                            font.pixelSize: 21
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: wireless.available ? wireless.message || "Scan for nearby networks" : "Wi-Fi scanning unavailable"
                            color: "#b9cce4"
                            font.pixelSize: 18
                        }
                        Text {
                            width: parent.width
                            visible: !wireless.available && text.length > 0
                            text: board.radioReport()
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: "#e3f1fa"
                            font.pixelSize: 18
                            lineHeight: 1.25
                        }
                        ListView {
                            id: networkList
                            width: parent.width
                            height: 368
                            clip: true
                            spacing: 8
                            model: []
                            delegate: Rectangle {
                                required property var modelData
                                width: networkList.width
                                height: 72
                                radius: 10
                                color: ListView.isCurrentItem ? "#204451" : "#122536"
                                Column {
                                    x: 14
                                    y: 10
                                    width: parent.width - 28
                                    spacing: 4
                                    Text {
                                        width: parent.width
                                        textFormat: Text.PlainText
                                        text: modelData.name
                                        elide: Text.ElideRight
                                        color: "white"
                                        font.pixelSize: 20
                                    }
                                    Text {
                                        textFormat: Text.PlainText
                                        text: modelData.detail
                                        color: "#b9cce4"
                                        font.pixelSize: 16
                                    }
                                }
                            }
                        }
                    }
                    Column {
                        width: parent.width
                        spacing: 16
                        visible: settingsColumn.controls
                        Text {
                            text: "Side button at Home"
                            color: "white"
                            font.pixelSize: 23
                        }
                        Text {
                            text: "Click once to lock. Hold for Power."
                            color: "#b9cce4"
                            font.pixelSize: 18
                        }
                        Action {
                            width: parent.width
                            height: 56
                            label: "Double click    " + root.shortcuts[root.doubleChoice]
                            onClicked: {
                                if (root.commit({
                                    doubleChoice: (root.doubleChoice + 1) % root.shortcuts.length
                                }))
                                    root.doubleChoice = root.dataStore.doubleChoice;
                            }
                        }
                        Action {
                            width: parent.width
                            height: 56
                            label: "Triple click    " + root.shortcuts[root.tripleChoice]
                            onClicked: {
                                if (root.commit({
                                    tripleChoice: (root.tripleChoice + 1) % root.shortcuts.length
                                }))
                                    root.tripleChoice = root.dataStore.tripleChoice;
                            }
                        }
                        Action {
                            width: parent.width
                            height: 56
                            label: "Docked mode    " + (root.dockedMode ? "On" : "Off")
                            onClicked: {
                                if (root.commit({
                                    dockedMode: !root.dockedMode
                                }))
                                    root.dockedMode = root.dataStore.dockedMode;
                            }
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: "Docked mode keeps the screen awake while power is connected. You can still lock it manually."
                            color: "#b9cce4"
                            font.pixelSize: 17
                        }
                        Action {
                            width: parent.width
                            height: 52
                            label: "Back to Settings"
                            onClicked: settingsColumn.controls = false
                        }
                    }
                }
            }
        }
        Keyboard {
            id: keyboard
            multiline: !!target && target === root.editor
            urlMode: root.browserOpen && !!browserView.item && (target === browserView.item.input || target === browserView.item.panel.urlInput)
            width: parent.width
            height: Math.min(root.browserOpen ? 248 : 220, Math.floor(parent.height * 0.56))
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.error ? 42 : 0
            target: browserView.item && browserView.item.editTarget ? browserView.item.editTarget : root.editor && root.editor.activeFocus && root.editing ? root.editor : root.eventName && root.eventName.activeFocus ? root.eventName : null
        }
        Text {
            anchors.bottom: parent.bottom
            width: parent.width
            text: root.error
            color: "#ffbba9"
            wrapMode: Text.Wrap
        }
    }
    MouseArea {
        id: homeEdge
        enabled: !root.locked && !!root.page && !root.alertShown && !(root.powerState & 15)
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: root.typingTurn ? 16 : parent.width
        height: root.typingTurn ? parent.height : 16
        visible: enabled
        onClicked: root.goHome()
        Rectangle {
            anchors.centerIn: parent
            width: root.typingTurn ? 4 : 84
            height: root.typingTurn ? 84 : 4
            radius: 2
            color: "#b9cce4"
        }
    }
    Rectangle {
        visible: root.notice !== ""
        z: 90
        radius: 12
        width: 360
        height: 52
        color: "#52e8c5"
        x: 60
        y: 535
        Text {
            anchors.centerIn: parent
            color: "#06252b"
            text: root.notice
            font.pixelSize: 17
        }
    }
    component QuickAction: Action {
        useTapHandler: false
        width: 212
        height: 74
        MouseArea {
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }
    Loader {
        anchors.fill: parent
        z: 92
        active: root.quickOpen
        sourceComponent: Rectangle {
            color: "#db06121f"
            MouseArea {
                y: 474
                width: parent.width
                height: parent.height - y
                onClicked: root.quickOpen = false
            }
            Rectangle {
                width: parent.width
                height: 474
                color: "#102336"
                QuickAction {
                    x: 352
                    y: 38
                    width: 106
                    height: 42
                    label: "Snap"
                    Accessible.name: "Save screenshot to Gallery"
                    onClicked: {
                        root.quickOpen = false;
                        Qt.callLater(function () {
                            if (!root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15))
                                root.saveScreen();
                        });
                    }
                }
                Column {
                    x: 22
                    y: 42
                    spacing: 14
                    Text {
                        width: 314
                        height: 32
                        elide: Text.ElideRight
                        text: root.clockSet ? Qt.formatDate(root.now, "dddd, MMMM d") : "Quick settings"
                        color: "white"
                        font.pixelSize: 22
                    }
                    Row {
                        spacing: 12
                        QuickAction {
                            label: "Lock now"
                            primary: true
                            onClicked: root.locked = true
                        }
                        QuickAction {
                            label: "Settings"
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Settings");
                            }
                        }
                    }
                    Row {
                        spacing: 12
                        QuickAction {
                            label: "New note"
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Notes");
                                if (root.page === "Notes" && !root.editing && root.editor)
                                    root.edit(null);
                            }
                        }
                        QuickAction {
                            label: "Power"
                            onClicked: {
                                root.quickOpen = false;
                                root.showPower = true;
                            }
                        }
                    }
                    Row {
                        spacing: 12
                        QuickAction {
                            height: 52
                            label: "Camera"
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Camera");
                            }
                        }
                        QuickAction {
                            height: 52
                            label: "Done"
                            onClicked: root.quickOpen = false
                        }
                    }
                    Column {
                        width: 436
                        spacing: 10
                        Row {
                            spacing: 12
                            QuickAction {
                                width: 72
                                height: 54
                                label: "−"
                                Accessible.name: "Volume down"
                                onClicked: root.setVolume(root.volume - 5)
                            }
                            QuickAction {
                                width: 268
                                height: 54
                                label: root.volume ? "Mute    " + root.volume + "%" : "Unmute"
                                onClicked: root.setVolume(root.volume ? 0 : root.unmuted)
                            }
                            QuickAction {
                                width: 72
                                height: 54
                                label: "+"
                                Accessible.name: "Volume up"
                                onClicked: root.setVolume(root.volume + 5)
                            }
                        }
                        Rectangle {
                            width: parent.width
                            height: 6
                            radius: 3
                            color: "#344b60"
                            Rectangle {
                                height: parent.height
                                radius: 3
                                color: root.mint
                                width: parent.width * root.volume / 100
                            }
                        }
                        Row {
                            spacing: 10
                            Text {
                                width: 258
                                height: 44
                                verticalAlignment: Text.AlignVCenter
                                text: ["Speaker unavailable", "Wheel adjusts volume", "Playing", "Speaker error"][root.audioState]
                                color: "#b9cce4"
                                font.pixelSize: 17
                            }
                            QuickAction {
                                width: 168
                                height: 44
                                label: "Test sound"
                                enabled: root.volume > 0 && root.audioState === 1
                                opacity: enabled ? 1 : 0.45
                                onClicked: if (!board.sound(1, root.volume))
                                    root.audioState = 0
                            }
                        }
                    }
                }
            }
        }
    }
    Loader {
        anchors.fill: parent
        z: 93
        active: root.locked
        sourceComponent: Rectangle {
            color: root.repaintPhase ? "#06121e" : "#06121f"
            Column {
                y: 168
                width: parent.width
                spacing: 8
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.clockSet ? Qt.formatDate(root.now, "dddd, MMMM d") : "Set the time in Clock"
                    color: "#b9cce4"
                    font.pixelSize: 23
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.clockSet ? root.timeText : "–:––"
                    color: "white"
                    font.pixelSize: root.twelveHour ? 76 : 94
                    font.weight: Font.DemiBold
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 46
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    visible: root.clockSet && root.nextAlarm > 0
                    text: root.nextAlarm ? "Alarm    " + Qt.formatDate(new Date(root.nextAlarm), "ddd") + "    " + root.formatTime(new Date(root.nextAlarm)) : ""
                    color: "#b9cce4"
                    font.pixelSize: 18
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.cable === 2 ? "Power connected" : root.cable === 1 ? "On battery" : ""
                    color: root.mint
                    font.pixelSize: 18
                }
            }
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 34
                spacing: 14
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Swipe up to unlock"
                    color: "white"
                    font.pixelSize: 22
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Or press the side button"
                    color: "#b9cce4"
                    font.pixelSize: 17
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 90
                    height: 5
                    radius: 3
                    color: root.mint
                }
            }
            MouseArea {
                anchors.fill: parent
                property real startX
                property real startY
                property bool lifted: false
                onPressed: mouse => {
                    startX = mouse.x;
                    startY = mouse.y;
                    lifted = false;
                }
                onPositionChanged: mouse => {
                    const rise = startY - mouse.y;
                    if (contains(Qt.point(mouse.x, mouse.y)) && rise >= 48 && rise > Math.abs(mouse.x - startX) * 1.35)
                        lifted = true;
                }
                onReleased: mouse => {
                    if (lifted && contains(Qt.point(mouse.x, mouse.y)) && !root.alertShown && !(root.powerState & 15))
                        root.locked = false;
                }
            }
        }
    }
    Rectangle {
        visible: root.alertShown
        anchors.fill: parent
        color: "#ee06121f"
        z: 95
        MouseArea {
            anchors.fill: parent
        }
        Column {
            anchors.centerIn: parent
            spacing: 32
            width: 360
            Text {
                text: root.alarmRinging ? root.timerRinging ? "Alarm and timer" : "Alarm" : "Timer finished"
                color: "white"
                font.pixelSize: 34
            }
            Text {
                visible: root.alarmRinging
                text: root.timeText
                color: root.mint
                font.pixelSize: 42
            }
            Action {
                visible: root.alarmRinging
                width: parent.width
                height: 62
                label: "Snooze 9 minutes"
                onClicked: root.snoozeAlarm()
            }
            Text {
                visible: !root.volume || root.audioState === 0 || root.audioState === 3
                text: !root.volume ? "Muted" : "Speaker unavailable"
                color: "#b9cce4"
                font.pixelSize: 18
            }
            Action {
                width: parent.width
                height: 62
                label: "Dismiss"
                primary: true
                onClicked: root.alertShown = false
            }
        }
    }
    Item {
        id: power
        anchors.fill: parent
        z: 100
        readonly property int mode: root.powerState & 15
        readonly property int choice: (root.powerState >> 4) & 15
        readonly property bool checking: mode === 5 && ((root.powerState >> 8) & 15) === 0
        readonly property bool off: ((root.powerState >> 8) & 15) === 5
        readonly property bool allowed: !!(root.powerState & 4096)
        visible: mode !== 0
        Rectangle {
            anchors.fill: parent
            color: root.repaintPhase ? "#06121e" : "#06121f"
        }
        Rectangle {
            anchors.fill: parent
            color: "#e606121f"
        }
        Text {
            x: 24
            y: 79
            color: "white"
            font.pixelSize: 34
            font.weight: Font.DemiBold
            text: power.mode === 1 ? "Power" : power.mode === 2 ? (power.off ? "Power off?" : "Restart?") : power.mode === 3 ? (power.off ? "Powering off…" : "Restarting…") : power.mode === 5 ? (power.checking ? "USB connection" : "USB restart") : (power.off ? "Power off failed" : "Restart failed")
        }
        Item {
            anchors.fill: parent
            visible: power.mode === 1
            Action {
                x: 24
                y: 171
                width: 208
                height: 78
                label: "Restart"
                primary: power.choice === 4
            }
            Action {
                x: 248
                y: 171
                width: 208
                height: 78
                label: power.allowed ? "Power off" : "Unavailable"
                enabled: power.allowed
                primary: power.choice === 5
            }
            Action {
                id: checkUsb
                x: 24
                y: 330
                width: 432
                height: 64
                visible: !!(root.powerState & 16384)
                label: "Check USB connection"
            }
            Text {
                x: 24
                y: 427
                width: 432
                wrapMode: Text.Wrap
                text: "Tap an option, or turn the wheel and hold the side button to select."
                color: "#b9cce4"
                font.pixelSize: 17
            }
        }
        Text {
            x: 24
            y: 165
            width: 432
            wrapMode: Text.Wrap
            visible: power.mode !== 1
            color: "white"
            font.pixelSize: 19
            text: power.mode === 2 ? (board.persistent ? "Marathon data is on internal storage. The original system may start next time." : "Unsaved changes will be lost. The original system may start next time.") : power.mode === 3 ? "Wait 3½ seconds. Touching the screen or using a control cancels." : power.mode === 5 ? ["Starting", "USB clock unavailable", "Check USB mode", "Controller busy", "Waiting for Mac", "Connecting", "Mac connected", "Restart requested"][root.powerState >> 16] || "Waiting for Mac" : "The device did not complete the request."
        }
        Text {
            x: 24
            y: 322
            width: 432
            wrapMode: Text.Wrap
            color: "#b9cce4"
            font.pixelSize: 18
            visible: power.mode === 2 || power.mode === 5
            text: power.mode === 2 ? "Tap once below to confirm, then lift your finger and wait." : (root.powerState >> 16) >= 1 && (root.powerState >> 16) <= 3 ? "USB is unavailable. Tap to close." : power.checking ? "This check lasts one minute. Your device will stay on. Tap to close." : "USB restart is enabled for five minutes. Tap to cancel."
        }
        Action {
            x: 24
            y: 259
            width: 432
            height: 51
            visible: power.mode === 2 && !power.off && !board.testing
            label: "Allow USB restart for 5 minutes"
        }
        Action {
            x: 24
            y: 400
            width: 432
            height: 78
            visible: power.mode === 2
            label: power.off ? "Confirm power off" : "Confirm restart"
            primary: power.choice === 7
        }
        Action {
            x: 24
            y: 510
            width: 432
            height: 74
            label: power.mode === 4 ? "Back" : "Cancel"
            primary: power.choice === 0 || power.choice === 6
        }
    }
    Loader {
        id: journeyRunner
        active: board.testing && !!board.browserFixture && Qt.application.arguments.includes("--shuri-journeys")
        source: active ? "browser/Journeys.qml" : ""
    }
    Timer {
        interval: 140
        repeat: true
        running: board.testing && !!board.browserFixture
        property int phase: 0
        onTriggered: {
            try {
                if (!phase) {
                    root.locked = false;
                    root.open("Browser");
                    if (board.webAddress("file:///tmp/test") || board.webAddress("javascript:void(0)"))
                        throw Error("browser scheme");
                    phase = 1;
                    return;
                }
                const b = browserView.item;
                if (Qt.application.arguments.includes("--shuri-journeys")) {
                    phase = journeyRunner.item.step(phase, root, b, board, keyboard);
                    if (phase < 0) {
                        stop();
                        Qt.exit(0);
                    }
                    return;
                }
                if (phase === 1) {
                    b.input.forceActiveFocus();
                    if (!root.typingTurn)
                        throw Error("browser keyboard");
                    b.input.text = board.browserFixture;
                    b.enter();
                    phase = 2;
                    return;
                }
                if (b.message)
                    throw Error(b.message);
                if (b.busy || !b.location)
                    return;
                if (board.browserFixture.startsWith("https://")) {
                    if (phase === 2) {
                        if (!root.browserTitle || !board.checkFrame(root))
                            throw Error("live page not rendered");
                        console.log("Live", b.engine, root.browserTitle, b.scrollOffset);
                        for (let i = 0; i < 6; ++i)
                            root.dial(1);
                        phase = 3;
                        return;
                    }
                    if (phase === 3) {
                        if (b.scrollOffset < 300)
                            return;
                        if (!board.checkFrame(root))
                            throw Error("scroll capture");
                        console.log("Live scrolled", b.scrollOffset);
                        for (let i = 0; i < 8; ++i)
                            root.dial(-1);
                        phase = 4;
                        return;
                    }
                    if (b.scrollOffset !== 0)
                        return;
                    if (!board.checkFrame(root))
                        throw Error("return capture");
                    console.log("PASS live", b.engine, root.browserTitle, "returned to top");
                    stop();
                    Qt.exit(0);
                    return;
                }
                if (phase === 2) {
                    if (root.typingTurn || root.browserTitle !== "R1 first")
                        throw Error("browser result " + root.browserTitle);
                    b.toggleSave();
                    root.load();
                    if (!b.marked || b.bookmarks.length !== 1)
                        throw Error("browser bookmark");
                    phase = 3;
                    return;
                }
                if (phase === 3) {
                    if (b.scrollOffset !== 0)
                        throw Error("new page scroll position");
                    board.drag(root, 235, 500, 235, 252);
                    if (root.page !== "Browser")
                        throw Error("page drag minimized browser");
                    if (!board.webEngine) {
                        if (b.scrollOffset !== 248)
                            throw Error("touch did not scroll " + b.scrollOffset);
                        board.drag(root, 235, 252, 235, 500);
                        if (b.scrollOffset !== 0)
                            throw Error("touch did not return to top");
                        console.log("PASS lower page drag and reverse");
                    }
                    board.checkFrame(root);
                    for (let i = 0; i < 4; ++i)
                        root.dial(1);
                    phase = 6;
                    return;
                }
                if (phase === 6) {
                    if (b.scrollOffset < 265)
                        return;
                    if (b.scrollOffset > 279)
                        throw Error("unexpected scroll distance " + b.scrollOffset);
                    board.checkFrame(root);
                    console.log("PASS", b.engine, "wheel scrolled JS results", b.scrollOffset);
                    for (let i = 0; i < 5; ++i)
                        root.dial(-1);
                    phase = 7;
                    return;
                }
                if (phase === 7) {
                    if (b.scrollOffset !== 0)
                        return;
                    console.log("PASS", b.engine, "reversed wheel and clamped at top");
                    b.visit(board.browserFixture + "second");
                    phase = 4;
                    return;
                }
                if (phase === 4) {
                    if (b.current !== 1 || root.browserTitle !== "R1 second")
                        throw Error("browser next");
                    b.visit(b.history[0], 0);
                    phase = 5;
                    return;
                }
                if (b.current || root.browserTitle !== "R1 first")
                    throw Error("browser back");
                b.toggleSave();
                if (b.bookmarks.length)
                    throw Error("unsave");
                const engine = b.engine;
                root.goHome();
                if (browserView.item || root.openApps[0] !== "Browser")
                    throw Error("browser retained");
                root.dismiss("Browser");
                if (root.browserAddress || root.browserTitle || root.showTiles)
                    throw Error("close browser");
                console.log("PASS", engine, "local pages, keyboard, MMKV bookmarks, history, close and privacy");
                stop();
                Qt.exit(0);
            } catch (e) {
                console.error(e);
                stop();
                Qt.exit(9);
            }
        }
    }
    Timer {
        id: churn
        interval: 12
        repeat: true
        property int cycle: 0
        property int baseline: 0
        onTriggered: {
            if (cycle === 12)
                baseline = board.itemCount(root);
            if (cycle === 112) {
                const end = board.itemCount(root);
                console.log("Home objects, before and after 100 cycles", baseline, end);
                stop();
                Qt.exit(end > baseline + 2 ? 10 : 0);
                return;
            }
            root.open(["Clock", "Settings", "Calculator", "Gallery", "Camera"][cycle++ % 5]);
            root.goHome();
        }
    }
    Timer {
        interval: 450
        running: board.testing && !board.browserFixture
        onTriggered: {
            try {
                if (!root.dataStore || root.error || navigationButton.visible)
                    throw Error("initial state");
                if (!root.locked)
                    throw Error("boot lock");
                if (statusFont.status !== FontLoader.Ready || !statusBar.visible || !statusBar.lockGlyph.visible || !statusBar.lockGlyph.text || statusBar.clockLabel.visible || !board.checkFrame(root))
                    throw Error("lock status bar");
                root.dial(1);
                board.drag(root, 380, 185, 380, 185);
                board.drag(root, 240, 550, 360, 520);
                if (!root.locked || root.page || root.openApps.length)
                    throw Error("lock input leak");
                board.drag(root, 240, 560, 245, 370);
                if (root.locked)
                    throw Error("unlock swipe");
                if (!statusBar.visible || statusBar.lockGlyph.visible || !statusBar.clockLabel.visible || statusBar.clockLabel.text !== (root.clockSet ? root.timeText : "Set clock") || !board.checkFrame(root))
                    throw Error("Home status bar");
                board.drag(root, 80, 148, 312, 148);
                if (root.page || root.openApps.length)
                    throw Error("app launched on drag");
                console.log("PASS shared Marathon lock and Home status bar");
                board.drag(root, 230, 26, 215, 160);
                if (!root.quickOpen)
                    throw Error("quick settings");
                const v = root.volume;
                root.dial(root.reverse ? -1 : 1);
                if (root.volume !== v + 5)
                    throw Error("volume wheel");
                board.drag(root, 240, 358, 240, 358);
                if (root.volume !== 0)
                    throw Error("mute tap");
                root.flushVolume();
                root.volume = 12;
                root.load();
                if (root.volume !== 0 || root.unmuted !== v + 5)
                    throw Error("mute restore");
                board.drag(root, 240, 358, 240, 358);
                if (root.volume !== v + 5)
                    throw Error("unmute tap");
                root.setVolume(v);
                if (root.audioState || board.sound(1, 50))
                    throw Error("false audio readiness");
                console.log("PASS quick volume wheel, mute, MMKV restore and unmute");
                board.checkFrame(root);
                board.drag(root, 110, 105, 110, 105);
                if (!root.locked || root.quickOpen || root.page)
                    throw Error("quick lock " + [root.locked, root.quickOpen, root.page]);
                root.dial(0);
                console.log("PASS pull down, lock and return");
                if (!autoLock.running || autoLock.interval !== 60000)
                    throw Error("default idle");
                root.delayIndex = 4;
                if (autoLock.running)
                    throw Error("Never");
                root.delayIndex = 1;
                if (!autoLock.running || autoLock.interval !== 15000)
                    throw Error("15 seconds");
                root.delayIndex = 0;
                root.dial(0);
                if (!homeClick.running)
                    throw Error("single click");
                root.dial(0);
                if (root.page || !homeClick.running)
                    throw Error("early double click");
                homeClick.finish();
                if (root.page !== "Camera" || homeClick.running)
                    throw Error("double click");
                root.open("");
                root.dial(0);
                root.dial(0);
                root.dial(0);
                if (root.page !== "Gallery" || homeClick.running)
                    throw Error("triple click");
                root.dismiss("Gallery");
                root.open("");
                root.dockedMode = true;
                root.cable = 2;
                if (autoLock.running || root.effectiveDelay !== 4)
                    throw Error("docked");
                root.cable = 1;
                if (!autoLock.running || root.effectiveDelay !== 0)
                    throw Error("unplugged");
                root.dockedMode = false;
                root.cable = 0;
                root.showQuick();
                board.drag(root, 115, 285, 115, 285);
                if (root.quickOpen || root.page !== "Camera")
                    throw Error("quick camera");
                root.cameraReady = true;
                root.dial(root.reverse ? -1 : 1);
                if (!root.frontCamera)
                    throw Error("camera wheel front");
                root.dial(root.reverse ? 1 : -1);
                if (root.frontCamera)
                    throw Error("camera wheel rear");
                root.cameraReady = false;
                console.log("PASS wheel selects front and rear before shutter");
                root.dial(0);
                if (!cameraClick.running || root.exposing)
                    throw Error("premature shutter");
                root.dial(0);
                if (cameraClick.running || root.exposing || root.page)
                    throw Error("camera close");
                root.open("Camera");
                root.dial(0);
                root.locked = true;
                if (cameraClick.running || root.cameraReady)
                    throw Error("locked pending shutter");
                root.dial(0);
                const photoCount = root.photos.length;
                root.exposing = true;
                root.locked = true;
                if (root.exposing || root.cameraReady || root.page !== "Camera" || root.photos.length !== photoCount)
                    throw Error("late locked photo");
                root.dial(0);
                root.open("");
                console.log("PASS lock cancels pending shutter and abandons in-flight camera result");
                console.log("PASS docked and unplugged, triple click, quick camera, double click close without capture");
                root.dismiss("Camera");
                root.open("");
                root.dial(1);
                root.dial(0);
                if (root.page !== "Calendar")
                    throw Error("wheel selection");
                root.dismiss("Calendar");
                root.open("");
                root.selection = 0;
                root.dial(0);
                root.touchActivity();
                if (homeClick.running)
                    throw Error("stale click");
                console.log("PASS idle settings, wheel select, Home click, camera double click and cancellation");
                root.open("Calculator");
                root.powerState = 16384 | 1;
                if (!checkUsb.visible || checkUsb.y < 310 || checkUsb.y + checkUsb.height > 400)
                    throw Error("USB check target");
                root.powerState = 16384 | (6 << 16) | 5;
                if (!power.checking || checkUsb.visible)
                    throw Error("passive USB mode");
                root.powerState = 16384 | (4 << 8) | 5;
                if (power.checking)
                    throw Error("armed USB mode");
                root.powerState = 8192;
                root.powerState = 0;
                root.goHome();
                if (!root.locked || root.page !== "Calculator")
                    throw Error("idle lock");
                root.dial(0);
                if (root.locked || root.page !== "Calculator")
                    throw Error("resume");
                root.dismiss("Calculator");
                root.open("");
                console.log("PASS boot, locked input, swipe, idle, side button and resume");
                root.toggleHome();
                if (root.page || root.showTiles || tileLoader.item)
                    throw Error("empty tiles opened");
                if (root.formatTime(new Date(2026, 0, 1, 0, 5)) !== "12:05 AM" || root.formatTime(new Date(2026, 0, 1, 12, 0)) !== "12:00 PM" || root.formatTime(new Date(2026, 0, 1, 23, 59)) !== "11:59 PM")
                    throw Error("AM/PM");
                console.log("Home child objects", board.itemCount(root));
                if (!board.checkFrame(root))
                    throw Error("frame capture");
                wheel.activated();
                if (root.page !== "Notes")
                    throw Error("selection");
                root.edit(null);
                editor.text = "First note\n";
                editor.cursorPosition = editor.length;
                if (keyboard.letters.join("") !== "qwertyuiopasdfghjklzxcvbnm")
                    throw Error("layout");
                keyboard.press("↵");
                if (!editor.text.endsWith("\n\n"))
                    throw Error("line break");
                keyboard.press("⌫");
                keyboard.press("Shift");
                keyboard.press("q");
                if (!editor.text.endsWith("Q"))
                    throw Error("touch input");
                keyboard.press("⌫");
                board.typeNote(root);
                if (!editor.text.endsWith("QNX"))
                    throw Error("keyboard input");
                if (!root.typingTurn || canvas.width !== 608 || canvas.height !== 448 || canvas.rotation !== -90)
                    throw Error("typing orientation");
                const pos = editor.cursorPosition;
                root.dial(-1);
                if (editor.cursorPosition !== pos - 1)
                    throw Error("wheel cursor");
                root.dial(1);
                if (editor.cursorPosition !== pos)
                    throw Error("wheel return");
                const key = keyboard.mapToItem(root.contentItem, 30, 20);
                if (Math.abs(key.x - (16 + canvas.height - keyboard.height + 20)) > 1 || Math.abs(key.y - 594) > 1)
                    throw Error("keyboard transform");
                const space = keyboard.mapToItem(root.contentItem, keyboard.width / 2, keyboard.height - keyboard.keyHeight / 2);
                board.drag(root, space.x, space.y, space.x - 19, space.y + 3);
                if (!editor.text.endsWith("QNX "))
                    throw Error("bottom row space tap lost");
                const del = keyboard.mapToItem(root.contentItem, keyboard.width * 0.7, keyboard.height - keyboard.keyHeight / 2);
                board.drag(root, del.x, del.y, del.x, del.y);
                if (!editor.text.endsWith("QNX"))
                    throw Error("rotated backspace lost");
                keyboard.press("Done");
                if (root.typingTurn || canvas.rotation !== 0 || !root.editing)
                    throw Error("portrait restore");
                editor.forceActiveFocus();
                if (!root.typingTurn || editor.cursorPosition !== pos)
                    throw Error("refocus");
                root.open("Calendar");
                if (!root.addEvent("Review") || !root.commit({
                    format: "12h"
                }))
                    throw Error("write");
                root.dataStore = null;
                root.load();
                const s = root.dataStore;
                if (s.notes[0].content !== "First note\nQNX" || s.nextId !== 2 || s.format !== "12h" || Dates.eventsOn(s.events, root.day)[0].title !== "Review")
                    throw Error("reload");
                root.open("");
                if (!root.showTiles)
                    throw Error("missing minimized covers");
                navigationButton.clicked();
                if (root.showTiles || !grid.visible)
                    throw Error("launcher toggle");
                const tileButton = navigationButton.mapToItem(root.contentItem, navigationButton.width / 2, navigationButton.height / 2);
                board.drag(root, tileButton.x, tileButton.y, tileButton.x + 19, tileButton.y);
                if (!root.showTiles)
                    throw Error("R1 touch missed tile switch");
                navigationButton.clicked();
                if (root.showTiles || !grid.visible)
                    throw Error("return from tile switch");
                wheel.stepped(1);
                wheel.stepped(1);
                wheel.activated();
                if (root.page !== "Calculator")
                    throw Error("wheel");
                for (const [key, expected] of [["7", "7"], ["+", "7 +"], ["2", "7 + 2"], ["=", "7 + 2 = 9"], ["3", "3"], ["C", "0"]]) {
                    calc.press(key);
                    if (readout.text !== expected)
                        throw Error("readout " + key + ": " + readout.text);
                }
                for (const key of ["7", "+", "5", "×", "3", "="])
                    calc.press(key);
                if (readout.text !== "7 + 5 × 3 = 22")
                    throw Error("precedence readout");
                for (const key of ["C", "7", "÷", "0", "="])
                    calc.press(key);
                if (!calc.errorText || readout.text !== calc.errorText)
                    throw Error("divide by zero");
                for (const key of ["C", "7", "+", "5", "×", "3", "="])
                    calc.press(key);
                if (Number(calc.display) !== 22)
                    throw Error("arithmetic");
                root.open("Clock");
                stopwatch.toggle(100);
                stopwatch.toggle(900);
                stopwatch.toggle(2000);
                stopwatch.toggle(2400);
                if (stopwatch.elapsed !== 1200)
                    throw Error("elapsed");
                countdown.toggle(200);
                countdown.sample(300200);
                if (!root.alertShown || countdown.ticking)
                    throw Error("timer");
                root.dial(0);
                if (root.alertShown)
                    throw Error("timer dismissal");
                const priorNow = root.now;
                const priorSet = root.clockSet;
                root.clockSet = true;
                root.now = new Date(2026, 11, 17, 6, 59, 50);
                root.clockView = 3;
                const alarmPage = alarmsView.item;
                if (!alarmPage)
                    throw Error("alarm page");
                if (root.alarms.length !== 0)
                    throw Error("unexpected existing alarm");
                alarmPage.edit(-1);
                root.dial(root.reverse ? -1 : 1);
                if (alarmPage.minute !== 1)
                    throw Error("alarm wheel");
                alarmPage.minute = 0;
                root.dial(0);
                root.load();
                if (root.alarms.length !== 1 || root.alarms[0].time !== "07:00")
                    throw Error("alarm restore");
                root.now = new Date(2026, 11, 17, 7, 0, 1);
                root.checkAlarms(root.now);
                if (!root.alertShown || !root.alarmRinging || root.alarms[0].enabled)
                    throw Error("alarm trigger");
                root.snoozeAlarm();
                root.load();
                if (root.alertShown || root.snooze !== root.now.getTime() + 540000)
                    throw Error("snooze");
                root.checkAlarms(new Date(root.snooze));
                if (!root.alertShown || !root.alarmRinging || root.snooze)
                    throw Error("snooze ring");
                root.dial(0);
                if (root.alertShown || root.nextAlarm)
                    throw Error("second alarm dismissal");
                if (Schedule.valid({
                    time: "25:00",
                    enabled: true,
                    repeat: [1],
                    due: 1
                }) || Schedule.valid({
                    time: "07:00",
                    enabled: true,
                    repeat: [2, 2],
                    due: 1
                }))
                    throw Error("invalid alarm accepted");
                const weekdays = Schedule.schedule("08:15", [1, 2, 3, 4, 5], true, new Date(2026, 11, 18, 8, 16));
                if (new Date(weekdays.due).getDay() !== 1 || !root.storeAlarms([weekdays]))
                    throw Error("weekday alarm");
                root.checkAlarms(new Date(weekdays.due + 180000));
                if (root.alertShown || root.nextAlarm <= weekdays.due)
                    throw Error("late repeat");
                root.storeAlarms([]);
                root.now = priorNow;
                root.clockSet = priorSet;
                root.clockView = 0;
                console.log("PASS alarm wheel, single ring, snooze reopen, dismissal, weekend and late repeat");
                root.open("Settings");
                settingsView.item.forceLayout();
                if (settingsView.item.implicitHeight > settingsView.height)
                    throw Error("settings overflow");
                settingsView.item.statusOpen = true;
                settingsView.item.forceLayout();
                if (settingsView.item.implicitHeight > settingsView.height || !settingsView.item.observing || settingsView.item.services.sound !== 0 || settingsView.item.services.scan !== false || settingsView.item.services.camera !== false || !board.storageDetail)
                    throw Error("device status");
                root.locked = true;
                if (settingsView.item.observing || settingsView.item.services.sound !== undefined)
                    throw Error("locked status");
                root.locked = false;
                root.dial(0);
                if (settingsView.item.statusOpen || settingsView.item.observing)
                    throw Error("device status back");
                console.log("PASS device status, missing hardware, lock suspension and button navigation");
                settingsView.item.networks = true;
                settingsView.item.forceLayout();
                if (settingsView.item.implicitHeight > settingsView.height || board.canScan())
                    throw Error("network settings");
                root.dial(0);
                if (settingsView.item.networks || root.page !== "Settings")
                    throw Error("network back");
                console.log("PASS network settings, missing service and button navigation");
                settingsView.item.controls = true;
                settingsView.item.forceLayout();
                if (settingsView.item.implicitHeight > settingsView.height)
                    throw Error("controls overflow");
                settingsView.item.controls = false;
                root.goHome();
                if (!navigationButton.visible || root.openApps.length !== 5 || !root.timeText || !board.system || !tileLoader.item || tileLoader.item.pages !== 2 || grid.visible)
                    throw Error("overview");
                if (notesView.item || calendarView.item || calculatorView.item || settingsView.item || clockViewLoader.item)
                    throw Error("inactive screen retained");
                if (!board.checkFrame(root))
                    throw Error("active covers");
                board.drag(root, 330, 602, 330, 602);
                if (tileLoader.item.sheet !== 1)
                    throw Error("tiles next");
                board.drag(root, 150, 602, 150, 602);
                if (tileLoader.item.sheet !== 0)
                    throw Error("tiles previous");
                root.locked = true;
                if (tileLoader.item || grid.visible)
                    throw Error("locked tile content");
                root.locked = false;
                board.checkFrame(root);
                board.drag(root, 95, 117, 130, 119);
                if (root.page || tileLoader.item.sheet !== 0)
                    throw Error("tile opened on drag");
                board.drag(root, 95, 117, 114, 121);
                if (root.page !== "Settings")
                    throw Error("tile reopen with thumb movement");
                board.drag(root, 240, 635, 240, 609);
                if (root.page !== "Settings")
                    throw Error("short touch exited");
                board.drag(root, 240, 576, 247, 513);
                if (root.page || !root.showTiles)
                    throw Error("edge swipe failed");
                root.open("Calculator");
                calc.clear();
                board.drag(root, 180, 580, 199, 584);
                if (root.page !== "Calculator" || calc.newNumber)
                    throw Error("bottom row tap lost");
                board.drag(root, 180, 580, 182, 516);
                if (root.page || calc.newNumber)
                    throw Error("bottom row drag mistyped");
                if (!root.showTiles)
                    throw Error("swipe did not minimize");
                root.dial(1);
                root.dial(1);
                if (tileLoader.item.cursor !== 1)
                    throw Error("wheel close selection");
                root.dial(0);
                if (!calc.isClear || calc.canUndo || root.openApps.includes("Calculator"))
                    throw Error("close calculator");
                root.open("Calendar");
                root.eventName.text = "draft";
                root.eventName.forceActiveFocus();
                if (!root.typingTurn)
                    throw Error("rotation missing");
                board.drag(root, 421, 290, 353, 292);
                if (root.page || root.eventName)
                    throw Error("calendar retained");
                root.open("Calendar");
                if (root.eventName.text !== "draft")
                    throw Error("lost draft");
                root.goHome();
                root.open("Gallery");
                root.goHome();
                root.open("Camera");
                root.goHome();
                if (!root.showTiles || !tileLoader.item)
                    throw Error("missing tiles");
                board.checkFrame(root);
                board.drag(root, 207, 286, 207, 286);
                if (root.openApps.includes("Camera") || root.page || root.openApps[0] !== "Gallery")
                    throw Error("close tap failed");
                countdown.toggle(board.monotonic());
                board.checkFrame(root);
                board.drag(root, 412, 51, 412, 51);
                if (!countdown.ticking)
                    throw Error("timer lost");
                countdown.reset();
                if (root.openApps.length || galleryView.item || cameraView.item || root.dataStore.notes.length !== 1 || tileLoader.item || !grid.visible || navigationButton.visible || closeAll.visible)
                    throw Error("close all");
                if (board.terminal())
                    throw Error("self-test launched a process");
                root.open("Clock");
                root.goHome();
                if (!root.showTiles || navigationButton.label !== "Apps")
                    throw Error("tile did not return");
                root.dial(1);
                root.dial(0);
                if (root.page !== "Clock" || root.openApps.length !== 1)
                    throw Error("wheel restore");
                root.goHome();
                board.checkFrame(root);
                board.drag(root, 206, 311, 206, 311);
                if (root.openApps.length || root.showTiles || !grid.visible || navigationButton.visible)
                    throw Error("last tile close");
                console.log("PASS live covers, paging, lock privacy, tap and wheel resume, individual close and close all");
                if (!root.commit({
                    delayIndex: 2,
                    reverse: true,
                    dockedMode: true,
                    doubleChoice: 2,
                    tripleChoice: 4
                }))
                    throw Error("MMKV settings write");
                root.load();
                if (!root.reverse || !root.dockedMode || root.delayIndex !== 2 || root.doubleChoice !== 2 || root.tripleChoice !== 4)
                    throw Error("MMKV restore");
                console.log("PASS React Native MMKV shell preferences and readback");
                const shotId = board.screenshot(root);
                if (!shotId || board.savedPhotos().length !== 1 || !board.removePhoto(shotId) || board.savedPhotos().length !== 0)
                    throw Error("MMKV gallery");
                console.log("PASS MMKV screenshot and deletion");
                const before = root.storage.getString("state");
                if (storage.set("state", "invalid") || storage.getString("state") !== before)
                    throw Error("invalid write");
                if (!storage.set("state", '{"version":99}'))
                    throw Error("future store setup");
                root.load();
                if (root.dataStore || root.commit({
                    format: "24h"
                }) || storage.getString("state") !== '{"version":99}')
                    throw Error("future store protection");
                console.log("PASS", board.system, "navigation, notes, calendar, preferences, calculator, clock, active tiles");
                churn.start();
            } catch (e) {
                console.error(e);
                Qt.exit(9);
            }
        }
    }
}
