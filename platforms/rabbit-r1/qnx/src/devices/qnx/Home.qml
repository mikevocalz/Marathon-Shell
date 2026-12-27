import QtQuick
import "../../shell/qml/ui/PhosphorGlyphs.js" as Icons
import "Alarms.js" as Schedule
import "storage/rn/createMMKV.mjs" as Storage
import "storage/rn/platform.mjs" as StoragePlatform
import QtQuick.Window
import "browser" as Web
import "sailtube" as Video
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
        if (galleryView.item)
            galleryView.item.clearWheelSelection();
        if (!locked && !(powerState & 15))
            autoLock.restartIfEnabled();
    }
    function scrollDial(view, step) {
        view.cancelFlick();
        const first = view.originY - view.topMargin;
        const last = Math.max(first, view.originY + view.contentHeight + view.bottomMargin - view.height);
        view.contentY = Math.max(first, Math.min(last, view.contentY + step * R1Theme.typography.sizeBody * 2));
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
            if (!step && lockLoader.item)
                lockLoader.item.unlock();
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
        if (page === "Phone" && phoneView.item) {
            phoneView.item.step(reverse ? -step : step);
            return;
        }
        if (page === "Hub" && hubView.item) {
            hubView.item.step(reverse ? -step : step);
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
        if (page === "Settings" && settingsView.item) {
            if (settingsView.item.controls) {
                if (!step)
                    settingsView.item.controls = false;
            } else
                settingsView.item.menu.step(reverse ? -step : step);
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
        if (page === "SailTube" && sailView.item) {
            sailView.item.input(step ? "wheel" : "action", reverse ? -step : step);
            return;
        }
        if (page === "Gallery" && galleryView.item && galleryView.item.moveWheel(reverse ? -step : step))
            return;
        if (step && page === "Notes" && notesView.item) {
            scrollDial(notesView.item.viewport, reverse ? -step : step);
            return;
        }
        if (step && page === "Calendar" && calendarView.item) {
            scrollDial(calendarView.item.viewport, reverse ? -step : step);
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
            if (cameraReady && !exposing && !cameraClick.running && !secondsLeft)
                frontCamera = (reverse ? -step : step) > 0;
        } else if (page === "") {
            selectionUntil = board.monotonic() + 5000;
            wheel.moveLauncher(reverse ? -step : step);
        }
    }
    title: "Marathon"
    color: R1Theme.colors.night
    // Canvas inset and header geometry, shared by the pages and the self-test.
    readonly property int margin: R1Theme.spacing.md
    readonly property int headerY: R1Theme.constants.touchTargetMinimum - margin
    readonly property int headerHeight: R1Theme.constants.touchTargetMinimum
    readonly property int pageTop: headerY + headerHeight + R1Theme.spacing.sm
    readonly property var apps: ["Notes", "Calendar", "Calculator", "Clock", "Settings", "Camera", "Gallery", "Browser", "Phone", "Hub"].concat(board.hasSailTube ? ["SailTube"] : [], board.hasTerminal ? ["Terminal"] : [])
    // App names are identifiers in code and shown through qsTranslate("R1Apps").
    readonly property var appTitles: [QT_TRANSLATE_NOOP("R1Apps", "Notes"), QT_TRANSLATE_NOOP("R1Apps", "Calendar"), QT_TRANSLATE_NOOP("R1Apps", "Calculator"), QT_TRANSLATE_NOOP("R1Apps", "Clock"), QT_TRANSLATE_NOOP("R1Apps", "Settings"), QT_TRANSLATE_NOOP("R1Apps", "Camera"), QT_TRANSLATE_NOOP("R1Apps", "Gallery"), QT_TRANSLATE_NOOP("R1Apps", "Browser"), QT_TRANSLATE_NOOP("R1Apps", "Phone"), QT_TRANSLATE_NOOP("R1Apps", "Hub"), QT_TRANSLATE_NOOP("R1Apps", "SailTube"), QT_TRANSLATE_NOOP("R1Apps", "Terminal")]
    property var photos: []
    property int preview: 0
    readonly property var lastShot: photos.find(entry => entry.album === "Camera")
    function reviewShot() {
        if (!lastShot || locked || exposing || page !== "Camera")
            return;
        const id = lastShot.id;
        open("Gallery");
        if (page === "Gallery")
            preview = id;
    }
    function stepPhoto(delta) {
        if (locked || page !== "Gallery" || !preview)
            return;
        const entries = galleryView.item ? galleryView.item.entries : photos;
        const index = entries.findIndex(entry => entry.id === preview);
        if (index >= 0 && entries[index + delta])
            preview = entries[index + delta].id;
    }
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
    // Moving pictures are in front: the panel keeps drawing and stays awake.
    readonly property bool watchingVideo: !quickOpen && !!sailView.item && sailView.item.watching
    readonly property bool fastClock: stopwatch.live || countdown.live
    property bool frontCamera: false
    property bool cameraReady: false
    property bool exposing: false
    property bool framing: false
    property int stillNumber: 0
    function discardStill() {
        if (framing) {
            framing = false;
            exposing = false;
            board.releaseCamera();
        }
        if (stillNumber) {
            stillNumber = 0;
            board.clearStill();
        }
    }
    onFrontCameraChanged: discardStill()
    readonly property bool previewAllowed: page === "Camera" && cameraReady && !locked && !quickOpen && !alertShown && !(powerState & 15)
    onPreviewAllowedChanged: if (!previewAllowed)
        discardStill()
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
            if (root.framing) {
                const result = board.readStill();
                if (!result)
                    return;
                root.framing = false;
                root.exposing = false;
                if (result > 0)
                    root.stillNumber++;
                else {
                    root.notice = qsTr("Preview unavailable");
                    clearNotice.restart();
                }
                return;
            }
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
                root.notice = qsTr("Photo could not be saved");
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
        notice = n ? qsTr("Saved to Gallery") : qsTr("Gallery full. Remove an image first.");
        clearNotice.restart();
    }
    readonly property bool persistentStorage: board.persistent
    // VoicePort::State. A successful dial request alone never indicates connection.
    property int lineState: 0
    readonly property string voiceLabel: [qsTr("Voice unavailable"), qsTr("Checking SIM"), qsTr("No voice service"), qsTr("Ready"), qsTr("Dialing…"), qsTr("Ringing…"), qsTr("Incoming call"), qsTr("In call"), qsTr("Ending…"), qsTr("Call failed"), qsTr("On hold")][lineState]
    property string callNumber: ""
    property int missed: 0
    readonly property bool callPresent: (lineState >= 4 && lineState <= 8) || lineState === 10
    function pollLine() {
        const next = board.voicePoll();
        if (lineState === 6 && [1, 2, 3, 9].includes(next))
            missed++;
        lineState = next;
        if (!callPresent || lineState === 6)
            callNumber = "";
    }
    function startPhone(number) {
        if (locked || quickOpen || alertShown || page !== "Phone" || (powerState & 15) || !board.voiceDial(number))
            return false;
        callNumber = number;
        pollLine();
        return lineState === 4;
    }
    function answerPhone() {
        if (!locked && !quickOpen && !alertShown && !(powerState & 15) && page === "Phone") {
            board.voiceAnswer();
            pollLine();
        }
    }
    function endPhone() {
        board.voiceEnd();
        pollLine();
    }
    Timer {
        repeat: true
        running: !board.testing
        interval: root.lineState === 0 ? 5000 : 150
        triggeredOnStart: true
        onTriggered: root.pollLine()
    }
    Action {
        anchors.horizontalCenter: parent.horizontalCenter
        y: R1Theme.constants.statusBarHeight
        z: 89
        visible: root.callPresent && root.page !== "Phone" && !root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15)
        primary: true
        label: root.lineState === 6 ? qsTr("Incoming call") : qsTr("Return to call")
        onClicked: root.open("Phone")
    }
    property string page: ""
    property var browserSession: null
    property var browserDrafts: ({})
    readonly property bool browserOpen: page === "Browser"
    // These apps draw their own header and use the whole screen.
    readonly property bool mediaPage: page === "Gallery" || page === "Camera"
    readonly property bool fullPage: mediaPage || browserOpen || page === "SailTube"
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
        board.setStreamLevel(next);
        // An app that is playing follows the level by itself.
        if (!next || (audioState === 2 && !(sailView.item && sailView.item.watching)))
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
    readonly property var shortcuts: ["Camera", "Gallery", "Notes", "Clock", "Settings", QT_TRANSLATE_NOOP("R1Apps", "Lock")]
    property int doubleChoice: 0
    property int tripleChoice: 1
    property bool dockedMode: false
    readonly property int effectiveDelay: (dockedMode && cable === 2) || watchingVideo ? 4 : delayIndex
    Timer {
        id: cameraClick
        interval: 340
        onTriggered: root.shutter()
    }
    property int timerIndex: 0
    property int secondsLeft: 0
    readonly property int shutterDelay: [0, 3, 10, 15][timerIndex]
    readonly property bool canShoot: !locked && !quickOpen && !alertShown && !(powerState & 15) && page === "Camera" && cameraReady && !exposing && photos.length < 4
    onCanShootChanged: if (!canShoot) {
        secondsLeft = 0;
        cameraClick.stop();
    }
    onPageChanged: {
        cameraClick.stop();
        timerIndex = 0;
        secondsLeft = 0;
    }
    Timer {
        interval: 1000
        repeat: true
        running: root.secondsLeft > 0 && root.canShoot
        onTriggered: {
            if (!root.canShoot || !root.secondsLeft)
                return;
            root.secondsLeft--;
            if (!root.secondsLeft)
                root.captureNow();
        }
    }
    function shutter() {
        if (secondsLeft)
            secondsLeft = 0;
        else if (canShoot && shutterDelay)
            secondsLeft = shutterDelay;
        else
            captureNow();
    }
    function captureNow(previewOnly = false) {
        if (locked || quickOpen || alertShown || (powerState & 15) || page !== "Camera" || !cameraReady || exposing || (!previewOnly && photos.length >= 4))
            return;
        if (previewOnly && (secondsLeft || cameraClick.running))
            return;
        exposing = board.takePhoto(frontCamera);
        framing = exposing && previewOnly;
        if (!exposing) {
            notice = qsTr("Camera busy");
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
    readonly property string wifiLabel: [qsTr("Wi-Fi status unavailable"), qsTr("Wi-Fi hardware unavailable"), qsTr("Wi-Fi is off"), qsTr("Wi-Fi waiting for a connection"), qsTr("Wi-Fi has an IP address")][wifiState]
    property bool systemTime: new Date().getFullYear() >= 2026
    property bool reverse: false
    property int batteryMv: 0
    property int cable: 0
    property int delayIndex: 0
    property bool clockSet: new Date().getFullYear() >= 2026
    property double offset: captureEpochMs > 0 ? captureEpochMs - Date.now() : clockSet ? 0 : new Date(2026, 11, 17, 8, 9).getTime() - Date.now()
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
            error = qsTr("Storage unavailable. Existing data has been preserved.");
        }
    }
    function commit(change) {
        if (!dataStore)
            return false;
        const next = Object.assign({}, dataStore, change);
        if (!storage.set("state", JSON.stringify(next))) {
            error = qsTr("Could not save. Check free space and permissions.");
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
                error = qsTr("Terminal could not start.");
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
        board.setStreamLevel(volume);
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
        // Keep key detents on the board dial path. Editors own their arrow keys.
        readonly property bool pageHandlesDial: root.page === "Browser" ? !!browserView.item && !browserView.item.editTarget : root.page !== "Terminal"
        enabled: !root.locked && !root.alertShown && !(root.powerState & 15) && (root.quickOpen || (!keyboard.visible && pageHandlesDial))
        activationEnabled: !root.quickOpen && !root.page
        onStepped: direction => root.dial(direction)
        function moveLauncher(direction) {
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
        onActivated: browserView.item ? browserView.item.back() : root.page === "SailTube" && sailView.item ? sailView.item.input("back", 0) : root.editing ? root.saveNote() : root.open("")
    }
    Shortcut {
        sequence: "Ctrl+S"
        enabled: !root.locked && root.editing
        onActivated: root.saveNote()
    }
    property bool repaintPhase: false
    // The repaint phase alternates the fill by one step of blue so the panel
    // driver sees a changed frame; Qt.darker keeps it on the night role.
    readonly property color repaintFill: repaintPhase ? Qt.darker(R1Theme.colors.night, 1.02) : R1Theme.colors.night
    Rectangle {
        anchors.fill: parent
        color: root.repaintFill
    }
    Rectangle {
        anchors.fill: parent
        visible: ["Phone", "Hub", "Settings"].includes(root.page)
        gradient: Gradient {
            GradientStop {
                position: 0
                color: "#0a1110"
            }
            GradientStop {
                position: 1
                color: "#031710"
            }
        }
    }
    FontLoader {
        source: "fonts/Archivo-Variable.ttf"
    }
    FontLoader {
        source: "fonts/SpaceGrotesk-Variable.ttf"
    }
    FontLoader {
        source: "fonts/SpaceMono-Regular.ttf"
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
        height: R1Theme.constants.statusBarHeight
        visible: !root.alertShown && ((root.powerState & 15) !== 0 || root.locked || root.quickOpen || (!root.fullPage && !root.typingTurn))
        iconFamily: statusFont.name
        leftColor: R1Theme.colors.textPrimary
        centerColor: R1Theme.colors.textPrimary
        rightColor: R1Theme.colors.textPrimary
        pageMargin: R1Theme.spacing.md
        padding: R1Theme.spacing.xs
        iconSize: R1Theme.constants.iconSizeSmall
        smallSize: R1Theme.typography.sizeBody
        extraSmallSize: R1Theme.typography.sizeFootnote
        tinySize: R1Theme.typography.sizeCaption
        timeString: root.clockSet ? root.timeText : qsTr("Set clock")
        isOnLockScreen: root.locked
        isLocked: root.locked
        isPluggedIn: root.cable === 2
        // The R1 reports millivolts, not a calibrated state of charge.
        // A link with an IP address has no signal-strength measurement yet.
        // No dash for an unknown level: the glyph's accessible name says so.
        unavailableBatteryLabel: ""
        wifiUnavailableLabel: root.wifiState < 2 ? root.wifiLabel : ""
        isWifiOn: root.wifiState >= 3
        wifiConnected: root.wifiState === 4
        readonly property bool zonesEnabled: !root.locked && !root.quickOpen && !(root.powerState & 15)
        // The centre opens Clock, either side opens Quick settings. The zones
        // reach below the bar to a full touch target; the page header starts
        // under them.
        readonly property int clockZoneWidth: R1Theme.u(136)
        Item {
            objectName: "statusClockZone"
            anchors.horizontalCenter: parent.horizontalCenter
            width: statusBar.clockZoneWidth
            height: R1Theme.constants.touchTargetMinimum
            Accessible.role: Accessible.Button
            Accessible.name: root.clockSet ? qsTr("Clock, %1").arg(root.timeText) : qsTr("Set clock")
            Accessible.ignored: !statusBar.zonesEnabled
            Accessible.onPressAction: if (statusBar.zonesEnabled)
                root.open("Clock")
            TapHandler {
                enabled: statusBar.zonesEnabled
                onTapped: root.open("Clock")
            }
        }
        Repeater {
            model: 2
            Item {
                required property int index
                x: index ? (statusBar.width + statusBar.clockZoneWidth) / 2 : 0
                width: (statusBar.width - statusBar.clockZoneWidth) / 2
                height: R1Theme.constants.touchTargetMinimum
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Quick settings")
                Accessible.ignored: !statusBar.zonesEnabled || index > 0
                Accessible.onPressAction: if (statusBar.zonesEnabled)
                    root.showQuick()
                TapHandler {
                    enabled: statusBar.zonesEnabled
                    onTapped: root.showQuick()
                }
            }
        }
    }
    Item {
        id: canvas
        visible: !root.quickOpen && !root.locked
        anchors.centerIn: parent
        width: (root.typingTurn ? root.height : root.width) - 2 * root.margin
        height: (root.typingTurn ? root.width : root.height) - 2 * root.margin
        rotation: root.typingTurn ? -90 : 0
        // Home and tile controls belong to navigation, below the status area.
        Action {
            id: navigationButton
            visible: !root.fullPage && (!!root.page || root.openApps.length > 0)
            readonly property bool onGrid: !root.page && !root.showTiles
            x: onGrid ? (parent.width - width) / 2 : 0
            y: onGrid ? parent.height - height : root.headerY
            height: root.headerHeight
            z: 1
            label: root.page ? qsTr("Home") : root.showTiles ? qsTr("Apps") : qsTr("Tiles")
            primary: !!tileLoader.item && tileLoader.item.appsSelected
            onClicked: root.toggleHome()
        }
        Text {
            visible: !!root.page && !root.fullPage
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.headerY
            height: root.headerHeight
            width: parent.width - 2 * (Math.max(navigationButton.width, screenshotButton.width) + R1Theme.spacing.sm)
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: qsTranslate("R1Apps", root.page)
            color: R1Theme.colors.textPrimary
            font.pixelSize: root.width < 410 ? R1Theme.typography.sizeHeadline : R1Theme.typography.sizeTitle3
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
        }
        Action {
            id: screenshotButton
            y: root.headerY
            height: root.headerHeight
            anchors.right: parent.right
            label: qsTr("Screenshot")
            Accessible.name: qsTr("Save screenshot to Gallery")
            visible: !!root.page && !root.fullPage && !["Camera", "Gallery", "Phone", "Hub", "Settings"].includes(root.page)
            onClicked: root.saveScreen()
        }
        Action {
            id: closeAll
            visible: root.showTiles
            anchors.right: parent.right
            y: root.headerY
            height: root.headerHeight
            label: qsTr("Close all")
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
            anchors.topMargin: root.fullPage ? -root.margin : grid.visible ? root.headerY : root.pageTop
            anchors.leftMargin: root.fullPage ? -root.margin : 0
            anchors.rightMargin: root.fullPage ? -root.margin : 0
            anchors.bottomMargin: (grid.visible && navigationButton.visible ? root.headerHeight + R1Theme.spacing.sm : 0) + (root.error ? errorLine.height + R1Theme.spacing.sm : 0) + (keyboard.visible ? keyboard.height + R1Theme.spacing.xs : (root.browserOpen || root.mediaPage) && !root.error ? -root.margin : 0)
            Grid {
                id: grid
                visible: !root.page && !root.showTiles
                anchors.centerIn: parent
                columns: 3
                Repeater {
                    model: grid.visible ? root.apps : []
                    delegate: Item {
                        id: cell
                        required property string modelData
                        required property int index
                        readonly property string title: qsTranslate("R1Apps", modelData)
                        width: Math.floor(body.width / grid.columns)
                        height: Math.min(R1Theme.u(166), Math.floor(body.height / Math.ceil(root.apps.length / grid.columns)))
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: title
                        Accessible.onPressAction: root.open(modelData)
                        Keys.onReturnPressed: root.open(modelData)
                        Keys.onSpacePressed: root.open(modelData)
                        Chrome.MFocusPlate {
                            anchors.fill: parent
                            anchors.margins: R1Theme.u(3)
                            accent: R1Theme.colors.accent
                            corner: R1Theme.radius.squircle
                            stroke: R1Theme.u(2)
                            visible: !root.page && (parent.index === root.selection || cell.activeFocus)
                        }
                        Image {
                            id: icon
                            width: Math.min(R1Theme.constants.appIconSize, parent.height * 0.54)
                            height: width
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: (parent.height - height - label.height - label.anchors.topMargin) / 2
                            source: parent.modelData === "Hub" ? "hub.svg" : "../../apps/" + parent.modelData.toLowerCase() + "/assets/icon.svg"
                            sourceSize: Qt.size(R1Theme.u(100), R1Theme.u(100))
                            Accessible.ignored: true
                        }
                        Text {
                            id: label
                            anchors.top: icon.bottom
                            anchors.topMargin: R1Theme.spacing.xs
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(implicitWidth, parent.width - R1Theme.spacing.sm)
                            elide: Text.ElideRight
                            text: cell.title
                            font.pixelSize: R1Theme.typography.sizeFootnote
                            color: R1Theme.colors.textPrimary
                            Accessible.ignored: true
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
                id: phoneView
                anchors.fill: parent
                active: root.page === "Phone"
                enabled: !root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15)
                sourceComponent: Phone {
                    shell: root
                    iconFont: statusFont.name
                }
            }
            Loader {
                id: hubView
                anchors.fill: parent
                active: root.page === "Hub"
                enabled: !root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15)
                sourceComponent: Hub {
                    shell: root
                    iconFont: statusFont.name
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
                id: sailView
                anchors.fill: parent
                // Kept while its tile exists, so coming back finds the same place.
                active: board.hasSailTube && root.openApps.includes("SailTube")
                visible: root.page === "SailTube"
                sourceComponent: Video.SailTube {
                    foreground: root.page === "SailTube" && !root.locked && !root.alertShown && !(root.powerState & 15)
                }
            }
            Loader {
                id: notesView
                anchors.fill: parent
                active: root.page === "Notes"
                sourceComponent: Item {
                    property alias input: editor
                    readonly property var viewport: root.editing ? scroll : notesList
                    anchors.fill: parent
                    visible: root.page === "Notes" && !!root.dataStore
                    Action {
                        id: noteAction
                        label: root.editing ? qsTr("Save") : qsTr("New note")
                        primary: true
                        onClicked: root.editing ? root.saveNote() : root.edit(null)
                    }
                    ListView {
                        id: notesList
                        anchors.fill: parent
                        anchors.topMargin: noteAction.height + R1Theme.spacing.sm
                        clip: true
                        visible: !root.editing
                        model: root.dataStore ? Notes.sorted(root.dataStore.notes) : []
                        delegate: Text {
                            required property var modelData
                            width: ListView.view.width
                            height: R1Theme.constants.touchTargetMinimum
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                            color: R1Theme.colors.textPrimary
                            textFormat: Text.PlainText
                            text: Notes.titleOf(modelData.content) || qsTr("Untitled")
                            font.pixelSize: R1Theme.typography.sizeBody
                            Accessible.role: Accessible.Button
                            Accessible.name: text
                            Accessible.onPressAction: root.edit(modelData)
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
                        anchors.topMargin: noteAction.height + R1Theme.spacing.sm
                        clip: true
                        contentHeight: editor.height
                        TextEdit {
                            id: editor
                            width: scroll.width
                            height: Math.max(scroll.height, contentHeight)
                            color: R1Theme.colors.textPrimary
                            selectionColor: R1Theme.colors.accent
                            selectedTextColor: R1Theme.colors.textOnAccent
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: R1Theme.typography.sizeBody
                            Accessible.name: qsTr("Note")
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
                    property alias viewport: dayEvents
                    anchors.fill: parent
                    visible: root.page === "Calendar" && !!root.dataStore
                    Action {
                        id: previousDay
                        label: qsTr("Prev")
                        Accessible.name: qsTr("Previous day")
                        onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() - 1)
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        height: previousDay.height
                        verticalAlignment: Text.AlignVCenter
                        color: R1Theme.colors.textPrimary
                        text: Qt.formatDate(root.day, "ddd, d MMM yyyy")
                        font.pixelSize: R1Theme.typography.sizeBody
                    }
                    Action {
                        anchors.right: parent.right
                        label: qsTr("Next")
                        Accessible.name: qsTr("Next day")
                        onClicked: root.day = new Date(root.day.getFullYear(), root.day.getMonth(), root.day.getDate() + 1)
                    }
                    Rectangle {
                        y: add.y
                        width: parent.width - add.width - R1Theme.spacing.sm
                        height: add.height
                        radius: R1Theme.radius.xl
                        color: R1Theme.elevation.getSurface(4)
                        border.color: eventName.activeFocus ? R1Theme.colors.accent : R1Theme.colors.onContent(0.4)
                        border.width: eventName.activeFocus ? R1Theme.u(2) : 1
                        TextInput {
                            id: eventName
                            text: root.draft
                            anchors.fill: parent
                            anchors.margins: R1Theme.spacing.sm
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            color: R1Theme.colors.textPrimary
                            selectionColor: R1Theme.colors.accent
                            selectedTextColor: R1Theme.colors.textOnAccent
                            font.pixelSize: R1Theme.typography.sizeBody
                            maximumLength: 256
                            onAccepted: add.clicked()
                            Accessible.name: qsTr("All-day event")
                            Text {
                                visible: !eventName.text
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("All-day event")
                                color: R1Theme.colors.textSecondary
                                font: parent.font
                            }
                        }
                    }
                    Action {
                        id: add
                        anchors.right: parent.right
                        y: previousDay.height + R1Theme.spacing.sm
                        label: qsTr("Add")
                        primary: true
                        onClicked: if (root.addEvent(eventName.text)) {
                            eventName.clear();
                            canvas.forceActiveFocus();
                        }
                    }
                    ListView {
                        id: dayEvents
                        anchors.fill: parent
                        anchors.topMargin: add.y + add.height + R1Theme.spacing.sm
                        clip: true
                        model: root.dataStore ? Dates.eventsOn(root.dataStore.events, root.day) : []
                        delegate: Text {
                            required property var modelData
                            width: ListView.view.width
                            height: R1Theme.constants.touchTargetMinimum
                            verticalAlignment: Text.AlignVCenter
                            color: R1Theme.colors.textPrimary
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: modelData.title
                            font.pixelSize: R1Theme.typography.sizeBody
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
                        height: R1Theme.constants.inputHeight
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: R1Theme.typography.sizeBody
                        color: R1Theme.colors.textPrimary
                        font.pixelSize: R1Theme.typography.sizeTitle1
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                        width: parent.width
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                    }
                    Grid {
                        id: keypad
                        y: readout.height + R1Theme.spacing.xs
                        columns: 4
                        spacing: R1Theme.spacing.xs
                        Repeater {
                            model: ["C", "⌫", "%", "÷", "7", "8", "9", "×", "4", "5", "6", "−", "1", "2", "3", "+", "+/−", "0", ".", "="]
                            Action {
                                required property string modelData
                                width: (body.width - 3 * keypad.spacing) / 4
                                height: (body.height - keypad.y - 4 * keypad.spacing) / 5
                                label: modelData
                                Accessible.name: ({
                                        "C": qsTr("Clear"),
                                        "⌫": qsTr("Backspace"),
                                        "%": qsTr("Percent"),
                                        "÷": qsTr("Divide"),
                                        "×": qsTr("Multiply"),
                                        "−": qsTr("Minus"),
                                        "+": qsTr("Plus"),
                                        "+/−": qsTr("Change sign"),
                                        ".": qsTr("Decimal point"),
                                        "=": qsTr("Equals")
                                    })[modelData] || modelData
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
                    id: clockFace
                    visible: root.page === "Clock" && root.clockView === 0
                    width: parent.width
                    spacing: R1Theme.spacing.sm
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.timeText
                        color: R1Theme.colors.textPrimary
                        font.pixelSize: R1Theme.typography.sizeTitle1 * 1.5
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Qt.formatDate(root.now, "dddd, d MMMM yyyy")
                        color: R1Theme.colors.accent
                        font.pixelSize: R1Theme.typography.sizeBody
                    }
                    Text {
                        text: root.clockSet ? qsTr("Adjust session time") : qsTr("Set the date and local time")
                        color: R1Theme.colors.textSecondary
                        font.pixelSize: R1Theme.typography.sizeBody
                    }
                    Row {
                        id: steppers
                        spacing: R1Theme.spacing.xs
                        readonly property real columnWidth: (clockFace.width - 4 * spacing) / 5
                        Repeater {
                            model: [QT_TR_NOOP("Year"), QT_TR_NOOP("Month"), QT_TR_NOOP("Day"), QT_TR_NOOP("Hour"), QT_TR_NOOP("Min")]
                            Column {
                                required property int index
                                required property string modelData
                                spacing: R1Theme.spacing.sm
                                width: steppers.columnWidth
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: qsTr(parent.modelData)
                                    color: R1Theme.colors.textPrimary
                                    font.pixelSize: R1Theme.typography.sizeFootnote
                                }
                                Action {
                                    width: parent.width
                                    label: "+"
                                    Accessible.name: qsTr("%1 up").arg(qsTr(parent.modelData))
                                    onClicked: root.adjust(parent.index, 1)
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: parent.index === 3 && root.twelveHour ? Qt.formatTime(root.now, "h AP") : Qt.formatDateTime(root.now, ["yyyy", "MM", "dd", "HH", "mm"][parent.index])
                                    color: R1Theme.colors.accent
                                    font.pixelSize: R1Theme.typography.sizeTitle3
                                }
                                Action {
                                    width: parent.width
                                    label: "−"
                                    Accessible.name: qsTr("%1 down").arg(qsTr(parent.modelData))
                                    onClicked: root.adjust(parent.index, -1)
                                }
                            }
                        }
                    }
                    Action {
                        width: parent.width
                        label: qsTr("Use this time")
                        primary: true
                        onClicked: {
                            root.adjust(4, 0);
                            root.open("");
                        }
                    }
                    Text {
                        text: root.onlineTime ? qsTr("Time synced over the network") : root.systemTime && root.offset === 0 ? qsTr("Using the device clock") : qsTr("Waiting for network time")
                        color: R1Theme.colors.textSecondary
                        font.pixelSize: R1Theme.typography.sizeFootnote
                    }
                    Row {
                        id: clockTools
                        spacing: R1Theme.spacing.sm
                        readonly property real buttonWidth: (clockFace.width - 2 * spacing) / 3
                        Action {
                            width: clockTools.buttonWidth
                            label: root.nextAlarm ? qsTr("Alarms") + "  •" : qsTr("Alarms")
                            Accessible.name: root.nextAlarm ? qsTr("Alarms, next alarm set") : qsTr("Alarms")
                            onClicked: root.clockView = 3
                        }
                        Action {
                            width: clockTools.buttonWidth
                            label: stopwatch.ticking ? qsTr("Stopwatch") + "  •" : qsTr("Stopwatch")
                            Accessible.name: stopwatch.ticking ? qsTr("Stopwatch, running") : qsTr("Stopwatch")
                            onClicked: root.clockView = 1
                        }
                        Action {
                            width: clockTools.buttonWidth
                            label: countdown.ticking ? qsTr("Timer") + "  •" : qsTr("Timer")
                            Accessible.name: countdown.ticking ? qsTr("Timer, running") : qsTr("Timer")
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
                anchors.fill: parent
                active: root.page === "Camera"
                sourceComponent: Rectangle {
                    id: cameraPage
                    color: "black"
                    readonly property real unit: Math.min(width, height)
                    readonly property bool adjustable: root.cameraReady && !root.exposing && !cameraClick.running && !root.secondsLeft
                    MediaKey {
                        id: exitCamera
                        label: qsTr("Home")
                        glyph: "caret-left"
                        onClicked: root.toggleHome()
                    }
                    MediaKey {
                        anchors.horizontalCenter: parent.horizontalCenter
                        enabled: cameraPage.adjustable && root.canShoot
                        glyph: "timer"
                        label: root.shutterDelay ? qsTr("Timer · %1 s").arg(root.shutterDelay) : qsTr("Timer off")
                        onClicked: root.timerIndex = (root.timerIndex + 1) % 4
                        Text {
                            anchors.left: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#92deff"
                            font.pixelSize: parent.height * 0.34
                            text: root.shutterDelay ? qsTr("%1 s").arg(root.shutterDelay) : ""
                        }
                    }
                    MediaKey {
                        anchors.right: parent.right
                        glyph: "images"
                        enabled: !root.exposing
                        label: qsTr("Open Gallery")
                        onClicked: root.open("Gallery")
                    }
                    Rectangle {
                        anchors.top: exitCamera.bottom
                        anchors.bottom: controls.top
                        width: parent.width
                        color: "#101215"
                        Image {
                            anchors.fill: parent
                            source: root.stillNumber ? "image://still/" + root.stillNumber : ""
                            cache: false
                            fillMode: Image.PreserveAspectFit
                        }
                        MediaKey {
                            anchors.centerIn: parent
                            width: parent.width
                            height: parent.height
                            radius: 0
                            enabled: cameraPage.adjustable && root.previewAllowed
                            label: qsTr("Take a still preview")
                            onClicked: root.captureNow(true)
                            Column {
                                anchors.centerIn: parent
                                visible: !root.stillNumber || root.exposing || !!root.secondsLeft
                                spacing: cameraPage.unit * 0.035
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    font.family: root.secondsLeft ? Qt.application.font.family : statusFont.name
                                    font.pixelSize: cameraPage.unit * 0.15
                                    text: root.secondsLeft || Icons.Glyphs[root.cameraReady ? "camera" : "camera-slash"]
                                    color: "white"
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    color: "white"
                                    font.pixelSize: cameraPage.unit * 0.05
                                    text: !root.cameraReady ? qsTr("Camera unavailable") : root.exposing ? qsTr("Capturing…") : root.secondsLeft ? qsTr("Tap shutter to cancel") : qsTr("Tap for still preview")
                                }
                            }
                        }
                        Text {
                            anchors.bottom: parent.bottom
                            anchors.horizontalCenter: parent.horizontalCenter
                            bottomPadding: cameraPage.unit * 0.025
                            font.pixelSize: cameraPage.unit * 0.043
                            color: "white"
                            style: Text.Outline
                            styleColor: "black"
                            text: (root.stillNumber ? qsTr("Still preview · ") : "") + (root.frontCamera ? qsTr("Front") : qsTr("Rear"))
                            visible: root.cameraReady
                        }
                        DragHandler {
                            target: null
                            yAxis.enabled: false
                            onActiveChanged: if (!active && activeTranslation.x >= R1Theme.constants.touchTargetMinimum)
                                root.reviewShot()
                        }
                    }
                    Item {
                        id: controls
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: cameraPage.unit * 0.29
                        MediaKey {
                            objectName: "lastCameraPhoto"
                            anchors.verticalCenter: parent.verticalCenter
                            x: parent.width * 0.14 - width / 2
                            glyph: root.lastShot ? "" : "camera"
                            enabled: !root.exposing
                            label: root.lastShot ? qsTr("Open last photo in Gallery") : qsTr("Open Gallery")
                            onClicked: root.lastShot ? root.reviewShot() : root.open("Gallery")
                            radius: R1Theme.radius.squircle
                            plate: root.lastShot ? "transparent" : "#284e64"
                            MediaThumb {
                                anchors.fill: parent
                                anchors.margins: 2
                                objectName: "roundedShot"
                                photoId: root.lastShot ? root.lastShot.id : 0
                            }
                        }
                        MediaKey {
                            anchors.centerIn: parent
                            width: cameraPage.unit * 0.19
                            enabled: root.canShoot
                            label: root.secondsLeft ? qsTr("Cancel timer") : qsTr("Take photo")
                            onClicked: root.shutter()
                            Rectangle {
                                anchors.centerIn: parent
                                width: parent.width * 0.88
                                height: width
                                radius: width / 2
                                color: "white"
                                Text {
                                    anchors.centerIn: parent
                                    font.family: statusFont.name
                                    font.pixelSize: parent.width * 0.9
                                    text: Icons.Glyphs[root.secondsLeft ? "x" : "aperture"]
                                    color: "#191919"
                                }
                            }
                        }
                        MediaKey {
                            x: parent.width * 0.86 - width / 2
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: cameraPage.adjustable
                            label: root.frontCamera ? qsTr("Rear camera") : qsTr("Front camera")
                            objectName: "switchCamera"
                            glyph: "camera-rotate"
                            plate: root.frontCamera ? "#284e64" : "#25282e"
                            rotation: root.frontCamera ? 360 : 0
                            Behavior on rotation {
                                enabled: !R1Theme.motion.reduceMotion
                                NumberAnimation {
                                    duration: R1Theme.motion.durationFor("tap")
                                    easing.type: Easing.OutCubic
                                }
                            }
                            onClicked: root.frontCamera = !root.frontCamera
                        }
                    }
                }
            }
            Loader {
                id: galleryView
                anchors.fill: parent
                active: root.page === "Gallery"
                sourceComponent: Rectangle {
                    id: galleryPage
                    property string album: ""
                    readonly property var folders: ["Camera", "Screenshots"]
                    property int folderWheelIndex: -1
                    property int thumbWheelIndex: -1
                    onAlbumChanged: thumbWheelIndex = -1
                    property bool chrome: true
                    property int pendingRemoval: 0
                    readonly property real unit: Math.min(width, height)
                    readonly property var entries: album ? root.photos.filter(p => p.album === album) : root.photos
                    readonly property int position: entries.findIndex(p => p.id === root.preview)
                    function clearWheelSelection() {
                        folderWheelIndex = -1;
                        thumbWheelIndex = -1;
                    }
                    function nextWheelIndex(index, count, step) {
                        if (index < 0)
                            return step > 0 ? 0 : count - 1;
                        return Math.max(0, Math.min(count - 1, index + step));
                    }
                    function moveWheel(step) {
                        if (root.preview) {
                            if (!step)
                                return false;
                            root.stepPhoto(step);
                            return true;
                        }
                        if (!album) {
                            if (step)
                                folderWheelIndex = nextWheelIndex(folderWheelIndex, folders.length, step);
                            else if (folderWheelIndex >= 0)
                                album = folders[folderWheelIndex];
                            else
                                return false;
                            return true;
                        }
                        if (step) {
                            if (thumbs.count) {
                                thumbWheelIndex = nextWheelIndex(thumbWheelIndex, thumbs.count, step);
                                thumbs.positionViewAtIndex(thumbWheelIndex, GridView.Contain);
                            }
                            return true;
                        }
                        if (thumbWheelIndex < 0 || thumbWheelIndex >= entries.length)
                            return false;
                        root.preview = entries[thumbWheelIndex].id;
                        return true;
                    }
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: "#040e27"
                        }
                        GradientStop {
                            position: 0.58
                            color: "#091c34"
                        }
                        GradientStop {
                            position: 1
                            color: "#193947"
                        }
                    }
                    Connections {
                        target: root
                        function onPreviewChanged() {
                            galleryPage.chrome = true;
                            galleryPage.pendingRemoval = 0;
                        }
                    }
                    Column {
                        anchors.top: bar.bottom
                        width: parent.width
                        visible: !root.preview && !galleryPage.album
                        Repeater {
                            model: galleryPage.folders
                            MediaKey {
                                id: folder
                                required property string modelData
                                required property int index
                                plate: index === galleryPage.folderWheelIndex ? "#554ea1ce" : "transparent"
                                Accessible.selected: index === galleryPage.folderWheelIndex
                                readonly property var items: root.photos.filter(p => p.album === modelData)
                                readonly property string title: modelData === "Camera" ? qsTr("Photos") : qsTr("Screenshots")
                                width: galleryPage.width
                                height: Math.round(galleryPage.unit * 0.22)
                                radius: 0
                                label: title + ", " + items.length
                                onClicked: galleryPage.album = modelData
                                Text {
                                    anchors.right: cover.left
                                    anchors.rightMargin: folder.height * 0.16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: folder.items.length
                                    font.pixelSize: folder.height * 0.28
                                    font.weight: Font.Light
                                    color: "#8e9eaf"
                                }
                                Rectangle {
                                    id: cover
                                    x: folder.height * 1.06
                                    width: folder.height - R1Theme.spacing.sm
                                    height: width
                                    anchors.verticalCenter: parent.verticalCenter
                                    radius: R1Theme.radius.squircle
                                    color: folder.items.length ? "transparent" : "#173049"
                                    MediaThumb {
                                        anchors.fill: parent
                                        photoId: folder.items.length ? folder.items[0].id : 0
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        visible: !folder.items.length
                                        font.family: statusFont.name
                                        font.pixelSize: parent.height * 0.37
                                        color: "#9ab8cc"
                                        text: Icons.Glyphs[folder.modelData === "Camera" ? "camera" : "image"]
                                    }
                                }
                                Text {
                                    anchors.left: cover.right
                                    anchors.leftMargin: folder.height * 0.16
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: folder.title
                                    elide: Text.ElideRight
                                    font.pixelSize: folder.height * 0.28
                                    font.weight: Font.Light
                                    color: "white"
                                }
                            }
                        }
                    }
                    Text {
                        visible: !board.persistent && !root.preview && !galleryPage.album
                        anchors.bottom: parent.bottom
                        width: parent.width
                        padding: galleryPage.unit * 0.04
                        wrapMode: Text.Wrap
                        color: "white"
                        font.pixelSize: galleryPage.unit * 0.046
                        text: qsTr("Images clear when the device restarts.")
                    }
                    GridView {
                        id: thumbs
                        x: R1Theme.spacing.sm
                        anchors.topMargin: R1Theme.spacing.sm / 2
                        anchors.top: bar.bottom
                        anchors.bottom: parent.bottom
                        width: parent.width - 2 * x
                        visible: !root.preview && !!galleryPage.album
                        clip: true
                        cellWidth: width / (galleryPage.width > galleryPage.height ? 5 : 3)
                        cellHeight: cellWidth
                        model: galleryPage.album ? galleryPage.entries : []
                        delegate: MediaKey {
                            required property var modelData
                            required property int index
                            width: thumbs.cellWidth
                            height: thumbs.cellHeight
                            radius: R1Theme.radius.squircle
                            plate: index === galleryPage.thumbWheelIndex ? "#554ea1ce" : "transparent"
                            Accessible.selected: index === galleryPage.thumbWheelIndex
                            label: modelData.album === "Camera" ? qsTr("Photo") : qsTr("Screenshot")
                            onClicked: root.preview = modelData.id
                            MediaThumb {
                                anchors.fill: parent
                                anchors.margins: R1Theme.spacing.sm / 2
                                photoId: parent.modelData.id
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: !thumbs.count
                            text: galleryPage.album === "Camera" ? qsTr("No photos") : qsTr("No screenshots")
                            font.pixelSize: galleryPage.unit * 0.06
                            color: "#adc5d7"
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: root.preview > 0
                        color: "black"
                        Image {
                            anchors.fill: parent
                            cache: false
                            source: root.preview ? "image://roll/" + root.preview : ""
                            fillMode: Image.PreserveAspectFit
                            onSourceChanged: if (root.preview && !R1Theme.motion.reduceMotion)
                                revealPhoto.restart()
                            NumberAnimation on opacity {
                                id: revealPhoto
                                running: false
                                from: 0.55
                                to: 1
                                duration: R1Theme.motion.durationFor("tap")
                                easing.type: Easing.OutCubic
                            }
                        }
                        TapHandler {
                            onTapped: {
                                galleryPage.pendingRemoval = 0;
                                galleryPage.chrome = !galleryPage.chrome;
                            }
                        }
                        DragHandler {
                            target: null
                            onActiveChanged: {
                                if (active || Math.max(Math.abs(activeTranslation.x), Math.abs(activeTranslation.y)) < R1Theme.constants.touchTargetMinimum)
                                    return;
                                if (Math.abs(activeTranslation.x) > Math.abs(activeTranslation.y))
                                    root.stepPhoto(activeTranslation.x < 0 ? 1 : -1);
                                else
                                    galleryPage.showGrid();
                            }
                        }
                    }
                    function showGrid() {
                        if (!album && position >= 0)
                            album = entries[position].album;
                        root.preview = 0;
                    }
                    Rectangle {
                        id: bar
                        width: parent.width
                        height: back.height
                        visible: !root.preview || galleryPage.chrome
                        color: root.preview ? "#99000000" : "transparent"
                        Rectangle {
                            width: parent.width
                            height: 3
                            visible: !root.preview && !!galleryPage.album
                            color: "#00c3db"
                        }
                        MediaKey {
                            id: back
                            label: root.preview ? qsTr("Show thumbnails") : galleryPage.album ? qsTr("Gallery") : qsTr("Home")
                            glyph: "caret-left"
                            onClicked: {
                                if (root.preview)
                                    galleryPage.showGrid();
                                else if (galleryPage.album)
                                    galleryPage.album = "";
                                else
                                    root.toggleHome();
                            }
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: galleryPage.unit * 0.045
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - back.width - anchors.rightMargin
                            horizontalAlignment: Text.AlignRight
                            elide: Text.ElideRight
                            font.pixelSize: galleryPage.unit * 0.06
                            font.weight: Font.Light
                            color: "#8be3f4"
                            text: root.preview ? qsTr("%1 of %2").arg(galleryPage.position + 1).arg(galleryPage.entries.length) : !galleryPage.album ? qsTr("Gallery") : galleryPage.album === "Camera" ? qsTr("Photos") : qsTr("Screenshots")
                            Accessible.role: Accessible.Heading
                        }
                    }
                    Rectangle {
                        visible: root.preview > 0 && galleryPage.chrome
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: back.height
                        color: "#ad000000"
                        MediaKey {
                            x: parent.width * 0.16 - width / 2
                            glyph: galleryPage.pendingRemoval ? "x" : "grid-four"
                            label: galleryPage.pendingRemoval ? qsTr("Cancel") : qsTr("Show thumbnails")
                            onClicked: {
                                if (galleryPage.pendingRemoval)
                                    galleryPage.pendingRemoval = 0;
                                else
                                    galleryPage.showGrid();
                            }
                        }
                        MediaKey {
                            anchors.centerIn: parent
                            visible: !galleryPage.pendingRemoval
                            glyph: "camera"
                            label: qsTr("Camera")
                            onClicked: root.open("Camera")
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: !!galleryPage.pendingRemoval
                            text: qsTr("Delete image?")
                            color: "white"
                            font.pixelSize: galleryPage.unit * 0.05
                        }
                        MediaKey {
                            x: parent.width * 0.84 - width / 2
                            label: galleryPage.pendingRemoval ? qsTr("Confirm deletion") : qsTr("Remove")
                            glyph: galleryPage.pendingRemoval ? "check" : "trash"
                            onClicked: {
                                if (galleryPage.pendingRemoval !== root.preview) {
                                    galleryPage.pendingRemoval = root.preview;
                                    return;
                                }
                                galleryPage.pendingRemoval = 0;
                                if (board.removePhoto(root.preview)) {
                                    galleryPage.showGrid();
                                    root.photos = board.savedPhotos();
                                } else {
                                    root.notice = qsTr("Could not remove image");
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
                    property alias menu: settingsMenu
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
                    width: parent.width
                    spacing: R1Theme.spacing.sm
                    // Two buttons side by side share the row less one gap.
                    readonly property real halfWidth: (width - R1Theme.spacing.sm) / 2
                    SettingsList {
                        id: settingsMenu
                        shell: root
                        panel: settingsColumn
                        iconFont: statusFont.name
                        width: parent.width
                        height: settingsView.height
                        visible: !settingsColumn.controls && !settingsColumn.networks && !settingsColumn.statusOpen
                    }
                    Column {
                        visible: settingsColumn.statusOpen
                        width: parent.width
                        spacing: R1Theme.spacing.sm
                        Text {
                            text: qsTr("Device status")
                            color: R1Theme.colors.textPrimary
                            font.pixelSize: R1Theme.typography.sizeTitle3
                            font.weight: Font.DemiBold
                            Accessible.role: Accessible.Heading
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: board.storageDetail
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeFootnote
                        }
                        Text {
                            text: board.persistent ? qsTr("Gallery") + "    " + qsTr("%1 of 4 saved").arg(root.photos.length) : qsTr("New changes may be lost on restart.")
                            color: board.persistent ? R1Theme.colors.textSecondary : R1Theme.colors.warning
                            font.pixelSize: R1Theme.typography.sizeFootnote
                        }
                        Repeater {
                            model: settingsColumn.observing ? [[qsTr("Network time"), root.onlineTime ? qsTr("Synced") : qsTr("Waiting")], [qsTr("Wi-Fi"), [qsTr("Unknown"), qsTr("Unavailable"), qsTr("Off"), qsTr("No address"), qsTr("Has IP address")][root.wifiState]], [qsTr("Network scanner"), settingsColumn.services.scan ? qsTr("Available") : qsTr("Unavailable")], [qsTr("Camera service"), settingsColumn.services.camera ? qsTr("Available") : qsTr("Unavailable")], [qsTr("Sound service"), [qsTr("Unavailable"), qsTr("Ready"), qsTr("Playing"), qsTr("Stopped")][settingsColumn.services.sound || 0]], [qsTr("Battery"), root.batteryMv ? qsTr("%1 mV").arg(root.batteryMv) : qsTr("No reading")], [qsTr("Power"), [qsTr("Unknown"), qsTr("On battery"), qsTr("Connected")][root.cable]]] : []
                            delegate: Item {
                                required property var modelData
                                width: parent.width
                                height: R1Theme.spacing.xl
                                Accessible.role: Accessible.StaticText
                                Accessible.name: modelData[0] + ", " + modelData[1]
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: R1Theme.colors.textPrimary
                                    font.pixelSize: R1Theme.typography.sizeBody
                                    text: modelData[0]
                                    Accessible.ignored: true
                                }
                                Text {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: R1Theme.colors.textSecondary
                                    font.pixelSize: R1Theme.typography.sizeBody
                                    text: modelData[1]
                                    Accessible.ignored: true
                                }
                            }
                        }
                        Action {
                            width: parent.width
                            label: qsTr("Back to Settings")
                            onClicked: settingsColumn.statusOpen = false
                        }
                    }
                    Column {
                        id: wireless
                        visible: settingsColumn.networks
                        width: parent.width
                        spacing: R1Theme.spacing.sm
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
                                message = qsTr("Scan failed. Try again.");
                                return;
                            }
                            networkList.model = result.rows;
                            networkList.currentIndex = result.rows.length ? 0 : -1;
                            message = result.rows.length ? qsTr("Nearby networks") : qsTr("No networks found");
                        }
                        function search() {
                            if (!available || pending)
                                return;
                            networkList.model = [];
                            pending = board.startScan();
                            message = pending ? qsTr("Searching…") : qsTr("Scanner busy");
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
                            spacing: R1Theme.spacing.sm
                            Action {
                                width: settingsColumn.halfWidth
                                label: qsTr("Back to Settings")
                                onClicked: settingsColumn.networks = false
                            }
                            Action {
                                width: settingsColumn.halfWidth
                                label: wireless.pending ? qsTr("Scanning…") : qsTr("Scan")
                                primary: enabled
                                enabled: wireless.available && !wireless.pending
                                opacity: enabled ? 1 : 0.45
                                onClicked: wireless.search()
                            }
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: root.wifiLabel
                            color: R1Theme.colors.textPrimary
                            font.pixelSize: R1Theme.typography.sizeTitle3
                            Accessible.role: Accessible.Heading
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: wireless.available ? wireless.message || qsTr("Scan for nearby networks") : qsTr("Wi-Fi scanning unavailable")
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeBody
                        }
                        Text {
                            width: parent.width
                            visible: !wireless.available && text.length > 0
                            text: board.radioReport()
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeFootnote
                            lineHeight: 1.25
                        }
                        ListView {
                            id: networkList
                            width: parent.width
                            height: Math.max(0, settingsColumn.height - y)
                            clip: true
                            spacing: R1Theme.spacing.sm
                            model: []
                            delegate: Rectangle {
                                required property var modelData
                                width: networkList.width
                                height: R1Theme.constants.touchTargetMedium
                                radius: R1Theme.radius.xl
                                color: ListView.isCurrentItem ? R1Theme.colors.tealHalo : R1Theme.elevation.getSurface(3)
                                border.color: ListView.isCurrentItem ? R1Theme.colors.accent : "transparent"
                                border.width: R1Theme.u(2)
                                Accessible.role: Accessible.ListItem
                                Accessible.name: modelData.name + ", " + modelData.detail
                                Accessible.selected: ListView.isCurrentItem
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: R1Theme.spacing.md
                                    width: parent.width - 2 * x
                                    spacing: R1Theme.spacing.xs
                                    Text {
                                        width: parent.width
                                        textFormat: Text.PlainText
                                        text: modelData.name
                                        elide: Text.ElideRight
                                        color: R1Theme.colors.textPrimary
                                        font.pixelSize: R1Theme.typography.sizeBody
                                        Accessible.ignored: true
                                    }
                                    Text {
                                        width: parent.width
                                        elide: Text.ElideRight
                                        textFormat: Text.PlainText
                                        text: modelData.detail
                                        color: R1Theme.colors.textSecondary
                                        font.pixelSize: R1Theme.typography.sizeFootnote
                                        Accessible.ignored: true
                                    }
                                }
                            }
                        }
                    }
                    Column {
                        width: parent.width
                        spacing: R1Theme.spacing.sm
                        visible: settingsColumn.controls
                        Text {
                            text: qsTr("Side button at Home")
                            color: R1Theme.colors.textPrimary
                            font.pixelSize: R1Theme.typography.sizeTitle3
                            Accessible.role: Accessible.Heading
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: qsTr("Click once to lock. Hold for Power.")
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeBody
                        }
                        Action {
                            width: parent.width
                            label: qsTr("Double click") + "    " + qsTranslate("R1Apps", root.shortcuts[root.doubleChoice])
                            Accessible.name: qsTr("Double click, %1").arg(qsTranslate("R1Apps", root.shortcuts[root.doubleChoice]))
                            onClicked: {
                                if (root.commit({
                                    doubleChoice: (root.doubleChoice + 1) % root.shortcuts.length
                                }))
                                    root.doubleChoice = root.dataStore.doubleChoice;
                            }
                        }
                        Action {
                            width: parent.width
                            label: qsTr("Triple click") + "    " + qsTranslate("R1Apps", root.shortcuts[root.tripleChoice])
                            Accessible.name: qsTr("Triple click, %1").arg(qsTranslate("R1Apps", root.shortcuts[root.tripleChoice]))
                            onClicked: {
                                if (root.commit({
                                    tripleChoice: (root.tripleChoice + 1) % root.shortcuts.length
                                }))
                                    root.tripleChoice = root.dataStore.tripleChoice;
                            }
                        }
                        Action {
                            width: parent.width
                            label: qsTr("Docked mode")
                            primary: root.dockedMode
                            checkable: true
                            checked: root.dockedMode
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
                            text: qsTr("Docked mode keeps the screen awake while power is connected. You can still lock it manually.")
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeBody
                        }
                        Action {
                            width: parent.width
                            label: qsTr("Back to Settings")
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
            anchors.bottomMargin: root.error ? errorLine.height + R1Theme.spacing.sm : 0
            target: browserView.item && browserView.item.editTarget ? browserView.item.editTarget : sailView.item && sailView.item.editTarget ? sailView.item.editTarget : root.editor && root.editor.activeFocus && root.editing ? root.editor : root.eventName && root.eventName.activeFocus ? root.eventName : null
        }
        Text {
            id: errorLine
            anchors.bottom: parent.bottom
            width: parent.width
            text: root.error
            color: R1Theme.colors.error
            font.pixelSize: R1Theme.typography.sizeBody
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
        }
    }
    component MediaThumb: Image {
        required property int photoId
        readonly property int corner: Math.min(R1Theme.radius.squircle, Math.round(width * 0.24))
        sourceSize: Qt.size(Math.max(1, Math.round(width)), Math.max(1, Math.round(height)))
        source: photoId ? "image://thumbnail/" + photoId + "/" + corner : ""
        cache: false
    }
    component MediaKey: Rectangle {
        id: key
        required property string label
        property string glyph: ""
        property color plate: "transparent"
        signal clicked
        width: Math.max(R1Theme.constants.touchTargetMinimum, Math.round(Math.min(root.width, root.height) * 0.14))
        height: width
        radius: width / 2
        color: press.pressed || activeFocus ? "#554ea1ce" : plate
        opacity: enabled ? 1 : 0.42
        Accessible.name: label
        Accessible.role: Accessible.Button
        Accessible.onPressAction: if (enabled && visible)
            clicked()
        activeFocusOnTab: enabled && visible
        Keys.onSpacePressed: event => {
            if (!event.isAutoRepeat)
                clicked();
        }
        Keys.onReturnPressed: event => {
            if (!event.isAutoRepeat)
                clicked();
        }
        TapHandler {
            id: press
            onTapped: key.clicked()
        }
        Text {
            anchors.centerIn: parent
            text: Icons.Glyphs[key.glyph] || ""
            font.family: statusFont.name
            font.pixelSize: Math.round(key.height * 0.52)
            color: "white"
        }
    }
    Item {
        width: R1Theme.spacing.md
        height: parent.height
        enabled: !root.page && !root.locked && !root.alertShown && !root.quickOpen && !(root.powerState & 15)
        DragHandler {
            target: null
            yAxis.enabled: false
            onActiveChanged: if (!active && activeTranslation.x > root.width / 4 && parent.enabled)
                root.open("Hub")
        }
    }
    MouseArea {
        id: homeEdge
        enabled: !root.locked && !!root.page && !root.alertShown && !(root.powerState & 15)
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: root.typingTurn ? root.margin : parent.width
        height: root.typingTurn ? parent.height : root.margin
        visible: enabled
        onClicked: root.goHome()
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Home")
        Accessible.onPressAction: root.goHome()
        Rectangle {
            anchors.centerIn: parent
            readonly property int length: R1Theme.u(84)
            readonly property int thickness: R1Theme.spacing.xs
            width: root.typingTurn ? thickness : length
            height: root.typingTurn ? length : thickness
            radius: thickness / 2
            color: R1Theme.colors.textSecondary
        }
    }
    Rectangle {
        visible: root.notice !== ""
        z: 90
        radius: R1Theme.radius.xl
        width: parent.width - 2 * R1Theme.spacing.xxl
        height: Math.max(R1Theme.constants.touchTargetMinimum, noticeText.implicitHeight + 2 * R1Theme.spacing.sm)
        color: R1Theme.colors.accent
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: R1Theme.spacing.xxl + R1Theme.spacing.sm
        Accessible.role: Accessible.AlertMessage
        Accessible.name: root.notice
        Text {
            id: noticeText
            anchors.centerIn: parent
            width: parent.width - 2 * R1Theme.spacing.md
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: R1Theme.colors.textOnAccent
            text: root.notice
            font.pixelSize: R1Theme.typography.sizeBody
            Accessible.ignored: true
        }
    }
    component QuickAction: Action {
        property string glyph: ""
        flat: true
        Rectangle {
            visible: parent.glyph !== "" && parent.width >= R1Theme.u(172)
            width: R1Theme.constants.iconSizeMedium
            height: width
            radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: parent.primary ? "#125639" : R1Theme.colors.onContent(0.1)
            Text {
                anchors.centerIn: parent
                text: Icons.Glyphs[parent.parent.glyph] || ""
                color: R1Theme.colors.textPrimary
                font.family: statusFont.name
                font.pixelSize: R1Theme.constants.iconSizeSmall
            }
        }
        useTapHandler: false
        width: (root.width - 2 * root.margin - R1Theme.spacing.sm) / 2
        height: R1Theme.constants.touchTargetSmall
        MouseArea {
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }
    Loader {
        id: quickSheet
        anchors.fill: parent
        z: 92
        active: root.quickOpen
        sourceComponent: Rectangle {
            // The self-test reaches the sheet's controls by name, not by pixel.
            property alias lockButton: lockNow
            property alias cameraButton: quickCamera
            property alias muteButton: mute
            color: R1Theme.colors.inkGlass
            MouseArea {
                y: sheet.height
                width: parent.width
                height: parent.height - y
                onClicked: root.quickOpen = false
            }
            Rectangle {
                id: sheet
                width: parent.width
                height: quickContent.y + quickContent.height + R1Theme.spacing.lg
                color: "#091711"
                QuickAction {
                    id: quickShot
                    anchors.right: parent.right
                    anchors.rightMargin: root.margin
                    y: quickContent.y
                    width: implicitWidth
                    height: R1Theme.constants.touchTargetMinimum
                    label: qsTr("Screenshot")
                    Accessible.name: qsTr("Save screenshot to Gallery")
                    onClicked: {
                        root.quickOpen = false;
                        Qt.callLater(function () {
                            if (!root.locked && !root.quickOpen && !root.alertShown && !(root.powerState & 15))
                                root.saveScreen();
                        });
                    }
                }
                Column {
                    id: quickContent
                    x: root.margin
                    y: R1Theme.constants.statusBarHeight + R1Theme.spacing.sm
                    width: parent.width - 2 * root.margin
                    spacing: R1Theme.spacing.sm
                    Text {
                        width: parent.width - quickShot.width - R1Theme.spacing.sm
                        height: R1Theme.constants.touchTargetMinimum
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        text: root.clockSet ? Qt.formatDate(root.now, "dddd, MMMM d") : qsTr("Quick settings")
                        color: R1Theme.colors.accent
                        font.family: R1Theme.typography.bodyFace
                        font.pixelSize: R1Theme.typography.sizeTitle3
                        // Long dates shrink to body size before they elide.
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: R1Theme.typography.sizeBody
                        Accessible.role: Accessible.Heading
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        QuickAction {
                            id: lockNow
                            glyph: "lock"
                            label: qsTr("Lock now")
                            primary: true
                            onClicked: root.locked = true
                        }
                        QuickAction {
                            glyph: "gear"
                            label: qsTr("Settings")
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Settings");
                            }
                        }
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        QuickAction {
                            glyph: "notepad"
                            label: qsTr("New note")
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Notes");
                                if (root.page === "Notes" && !root.editing && root.editor)
                                    root.edit(null);
                            }
                        }
                        QuickAction {
                            glyph: "power"
                            label: qsTr("Power")
                            onClicked: {
                                root.quickOpen = false;
                                root.showPower = true;
                            }
                        }
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        QuickAction {
                            id: quickCamera
                            height: R1Theme.constants.touchTargetMinimum
                            glyph: "camera"
                            label: qsTr("Camera")
                            onClicked: {
                                root.quickOpen = false;
                                root.open("Camera");
                            }
                        }
                        QuickAction {
                            height: R1Theme.constants.touchTargetMinimum
                            glyph: "check"
                            label: qsTr("Done")
                            onClicked: root.quickOpen = false
                        }
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        QuickAction {
                            width: R1Theme.u(72)
                            height: R1Theme.constants.touchTargetMinimum
                            label: "−"
                            Accessible.name: qsTr("Volume down")
                            onClicked: root.setVolume(root.volume - 5)
                        }
                        // One toggle: its name is the action, its checked state
                        // is the mute, and the level is read out beside the track.
                        QuickAction {
                            id: mute
                            width: quickContent.width - 2 * (R1Theme.u(72) + parent.spacing)
                            height: R1Theme.constants.touchTargetMinimum
                            glyph: "speaker-slash"
                            label: qsTr("Mute")
                            primary: root.volume === 0
                            checkable: true
                            checked: root.volume === 0
                            onClicked: root.setVolume(root.volume ? 0 : root.unmuted)
                        }
                        QuickAction {
                            width: R1Theme.u(72)
                            height: R1Theme.constants.touchTargetMinimum
                            label: "+"
                            Accessible.name: qsTr("Volume up")
                            onClicked: root.setVolume(root.volume + 5)
                        }
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        Rectangle {
                            // Read by assistive technology through the value
                            // interface (value, minimumValue, maximumValue).
                            readonly property real value: root.volume
                            readonly property real minimumValue: 0
                            readonly property real maximumValue: 100
                            anchors.verticalCenter: parent.verticalCenter
                            width: quickContent.width - level.width - parent.spacing
                            height: R1Theme.spacing.lg
                            radius: height / 2
                            // The rest of the track carries the scale, so it
                            // keeps 3:1 against the sheet.
                            color: R1Theme.colors.onContent(0.12)
                            Accessible.role: Accessible.ProgressBar
                            Accessible.name: qsTr("Volume")
                            Rectangle {
                                height: parent.height
                                radius: parent.radius
                                color: "#146043"
                                width: parent.width * root.volume / 100
                            }
                        }
                        Text {
                            id: level
                            font.family: R1Theme.typography.monoFace
                            width: R1Theme.u(64)
                            horizontalAlignment: Text.AlignRight
                            text: root.volume ? qsTr("%1%").arg(root.volume) : qsTr("Muted")
                            color: R1Theme.colors.textPrimary
                            font.pixelSize: R1Theme.typography.sizeBody
                            Accessible.ignored: true
                        }
                    }
                    Row {
                        spacing: R1Theme.spacing.sm
                        Text {
                            width: quickContent.width - testSound.width - parent.spacing
                            height: R1Theme.constants.touchTargetMinimum
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.Wrap
                            text: [qsTr("Speaker unavailable"), qsTr("Wheel adjusts volume"), qsTr("Playing"), qsTr("Speaker error")][root.audioState]
                            color: R1Theme.colors.textSecondary
                            font.pixelSize: R1Theme.typography.sizeBody
                        }
                        QuickAction {
                            id: testSound
                            width: implicitWidth
                            height: R1Theme.constants.touchTargetMinimum
                            label: qsTr("Test sound")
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
    Loader {
        id: lockLoader
        anchors.fill: parent
        z: 93
        active: root.locked
        sourceComponent: Rectangle {
            id: lockFace
            property string pendingApp: ""
            function unlock() {
                if (root.alertShown || (root.powerState & 15))
                    return;
                const target = pendingApp;
                root.locked = false;
                if (target)
                    root.open(target);
            }
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: root.repaintPhase ? "#1d222b" : "#1e232c"
                }
                GradientStop {
                    position: 0.6
                    color: "#12342e"
                }
                GradientStop {
                    position: 1
                    color: "#020706"
                }
            }
            Column {
                y: R1Theme.constants.statusBarHeight + R1Theme.spacing.md
                width: parent.width
                spacing: R1Theme.spacing.sm
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.clockSet ? root.timeText : "–:––"
                    color: R1Theme.colors.textPrimary
                    font.family: R1Theme.typography.displayFace
                    font.pixelSize: Math.min(lockFace.height * 0.15, R1Theme.typography.sizeTitle1 * 2.5)
                    font.variableAxes: ({
                            "wght": 150,
                            "wdth": 92
                        })
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: R1Theme.typography.sizeTitle1
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.clockSet ? Qt.formatDate(root.now, "dddd") + "\n" + Qt.formatDate(root.now, "d MMMM") : qsTr("Set the time in Clock")
                    color: R1Theme.colors.textPrimary
                    font.family: R1Theme.typography.bodyFace
                    font.pixelSize: R1Theme.typography.sizeTitle3
                    lineHeight: 1.25
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.callPresent ? root.voiceLabel : root.missed ? qsTr("Missed calls: %1").arg(root.missed) : root.clockSet && root.nextAlarm ? qsTr("Alarm") + "   " + root.formatTime(new Date(root.nextAlarm)) : ""
                    font.family: R1Theme.typography.bodyFace
                    color: R1Theme.colors.accent
                    font.pixelSize: R1Theme.typography.sizeBody
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.cable === 2 ? qsTr("Power connected") : root.cable === 1 ? qsTr("On battery") : ""
                    color: R1Theme.colors.textSecondary
                    font.family: R1Theme.typography.bodyFace
                    font.pixelSize: R1Theme.typography.sizeFootnote
                }
            }
            Text {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: R1Theme.spacing.lg
                width: parent.width - 2 * (R1Theme.constants.touchTargetSmall + root.margin)
                anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter
                text: lockFace.pendingApp ? qsTr("Swipe up for %1").arg(qsTranslate("R1Apps", lockFace.pendingApp)) : qsTr("Swipe up to unlock")
                font.family: R1Theme.typography.bodyFace
                font.pixelSize: R1Theme.typography.sizeBody
                wrapMode: Text.WordWrap
                color: R1Theme.colors.textPrimary
            }
            Repeater {
                model: ["Phone", "Camera"]
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    width: R1Theme.constants.touchTargetSmall
                    height: width
                    radius: width / 2
                    x: index ? lockFace.width - width - root.margin : root.margin
                    y: lockFace.height - height - root.margin
                    z: 1
                    color: lockFace.pendingApp === modelData ? R1Theme.colors.tealHalo : R1Theme.colors.onContent(0.09)
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTranslate("R1Apps", modelData)
                    function selectApp() {
                        lockFace.pendingApp = lockFace.pendingApp === modelData ? "" : modelData;
                        shortcutExpiry.restart();
                    }
                    Accessible.onPressAction: selectApp()
                    TapHandler {
                        onTapped: parent.selectApp()
                    }
                    Text {
                        anchors.centerIn: parent
                        text: Icons.Glyphs[parent.index ? "camera" : "phone"]
                        font.family: statusFont.name
                        font.pixelSize: R1Theme.constants.iconSizeSmall
                        color: R1Theme.colors.textPrimary
                    }
                }
            }
            Timer {
                id: shortcutExpiry
                interval: 5000
                onTriggered: lockFace.pendingApp = ""
            }
            MouseArea {
                anchors.fill: parent
                // Screen readers unlock through the press action; touch
                // still needs the swipe so a pocket brush cannot unlock.
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Unlock")
                Accessible.description: qsTr("Swipe up, or press the side button")
                Accessible.onPressAction: lockFace.unlock()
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
                        lockFace.unlock();
                }
            }
        }
    }
    Rectangle {
        visible: root.alertShown
        anchors.fill: parent
        // A ringing alarm hides the page behind it, as the 0.93 night did.
        color: R1Theme.colors.keyboardBackground
        z: 95
        MouseArea {
            anchors.fill: parent
        }
        Column {
            anchors.centerIn: parent
            spacing: R1Theme.spacing.xl
            width: parent.width - 2 * R1Theme.spacing.xxl
            Text {
                text: root.alarmRinging ? root.timerRinging ? qsTr("Alarm and timer") : qsTr("Alarm") : qsTr("Timer finished")
                color: R1Theme.colors.textPrimary
                font.pixelSize: R1Theme.typography.sizeTitle1
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Text {
                visible: root.alarmRinging
                text: root.timeText
                color: R1Theme.colors.accent
                font.pixelSize: R1Theme.typography.sizeTitle1 * 1.25
            }
            Action {
                visible: root.alarmRinging
                width: parent.width
                height: R1Theme.constants.touchTargetSmall
                label: qsTr("Snooze 9 minutes")
                onClicked: root.snoozeAlarm()
            }
            Text {
                visible: !root.volume || root.audioState === 0 || root.audioState === 3
                text: !root.volume ? qsTr("Muted") : qsTr("Speaker unavailable")
                color: R1Theme.colors.textSecondary
                font.pixelSize: R1Theme.typography.sizeBody
            }
            Action {
                width: parent.width
                height: R1Theme.constants.touchTargetSmall
                label: qsTr("Dismiss")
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
        // The x, y, width and height values below are the hit regions in
        // physical/navigation.h (r1_hit), which serves this menu when the
        // board owns the panel. Change both together; do not scale them.
        Rectangle {
            anchors.fill: parent
            color: root.repaintFill
        }
        Text {
            x: 24
            y: 79
            color: R1Theme.colors.textPrimary
            font.pixelSize: R1Theme.typography.sizeTitle1
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
            text: power.mode === 1 ? qsTr("Power") : power.mode === 2 ? (power.off ? qsTr("Power off?") : qsTr("Restart?")) : power.mode === 3 ? (power.off ? qsTr("Powering off…") : qsTr("Restarting…")) : power.mode === 5 ? (power.checking ? qsTr("USB connection") : qsTr("USB restart")) : (power.off ? qsTr("Power off failed") : qsTr("Restart failed"))
        }
        Item {
            anchors.fill: parent
            visible: power.mode === 1
            Action {
                x: 24
                y: 171
                width: 208
                height: 78
                label: qsTr("Restart")
                primary: power.choice === 4
            }
            Action {
                x: 248
                y: 171
                width: 208
                height: 78
                label: power.allowed ? qsTr("Power off") : qsTr("Unavailable")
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
                label: qsTr("Check USB connection")
            }
            Text {
                x: 24
                y: 427
                width: 432
                wrapMode: Text.Wrap
                text: qsTr("Tap an option, or turn the wheel and hold the side button to select.")
                color: R1Theme.colors.textSecondary
                font.pixelSize: R1Theme.typography.sizeBody
            }
        }
        Text {
            x: 24
            y: 165
            width: 432
            wrapMode: Text.Wrap
            visible: power.mode !== 1
            color: R1Theme.colors.textPrimary
            font.pixelSize: R1Theme.typography.sizeBody
            text: power.mode === 2 ? (board.persistent ? qsTr("Marathon data is on internal storage. The original system may start next time.") : qsTr("Unsaved changes will be lost. The original system may start next time.")) : power.mode === 3 ? qsTr("Wait 3½ seconds. Touching the screen or using a control cancels.") : power.mode === 5 ? [qsTr("Starting"), qsTr("USB clock unavailable"), qsTr("Check USB mode"), qsTr("Controller busy"), qsTr("Waiting for Mac"), qsTr("Connecting"), qsTr("Mac connected"), qsTr("Restart requested")][root.powerState >> 16] || qsTr("Waiting for Mac") : qsTr("The device did not complete the request.")
        }
        Text {
            x: 24
            y: 322
            width: 432
            wrapMode: Text.Wrap
            color: R1Theme.colors.textSecondary
            font.pixelSize: R1Theme.typography.sizeBody
            visible: power.mode === 2 || power.mode === 5
            text: power.mode === 2 ? qsTr("Tap once below to confirm, then lift your finger and wait.") : (root.powerState >> 16) >= 1 && (root.powerState >> 16) <= 3 ? qsTr("USB is unavailable. Tap to close.") : power.checking ? qsTr("This check lasts one minute. Your device will stay on. Tap to close.") : qsTr("USB restart is enabled for five minutes. Tap to cancel.")
        }
        Action {
            x: 24
            y: 259
            width: 432
            height: 51
            visible: power.mode === 2 && !power.off && !board.testing
            label: qsTr("Allow USB restart for 5 minutes")
        }
        Action {
            x: 24
            y: 400
            width: 432
            height: 78
            visible: power.mode === 2
            label: power.off ? qsTr("Confirm power off") : qsTr("Confirm restart")
            primary: power.choice === 7
        }
        Action {
            x: 24
            y: 510
            width: 432
            height: 74
            label: power.mode === 4 ? qsTr("Back") : qsTr("Cancel")
            primary: power.choice === 0 || power.choice === 6
        }
    }
    Loader {
        active: board.testing && board.hasSailTube
        source: active ? "sailtube/ShellTest.qml" : ""
        onLoaded: item.start(root, sailView, keyboard, autoLock)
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
        property int baseline: -1
        readonly property var apps: ["Clock", "Settings", "Calculator", "Gallery", "Camera"]
        readonly property var views: [clockViewLoader, settingsView, calculatorView, galleryView, cameraView]
        function atHome() {
            return !root.page && !root.locked && !root.alertShown && views.every(view => !view.item);
        }
        onTriggered: {
            // Compare the same point in a complete five-app round. Loader
            // teardown uses deferred deletion; count only after the event loop
            // has had the same quiet period at both checkpoints.
            if ((cycle === 15 && baseline < 0) || cycle === 115) {
                stop();
                churnCheckpoint.start();
                return;
            }
            const index = cycle % apps.length;
            root.open(apps[index]);
            if (root.page !== apps[index] || !views[index].item) {
                console.error("Home churn failed to mount", apps[index], cycle);
                stop();
                Qt.exit(10);
                return;
            }
            root.goHome();
            if (!atHome()) {
                console.error("Home churn failed to unload", apps[index], cycle);
                stop();
                Qt.exit(10);
                return;
            }
            ++cycle;
        }
    }
    Timer {
        id: churnCheckpoint
        interval: 100
        onTriggered: {
            if (!churn.atHome()) {
                console.error("Home churn checkpoint is not on an unloaded Home", churn.cycle);
                Qt.exit(10);
                return;
            }
            const count = board.itemCount(root);
            if (churn.baseline < 0) {
                churn.baseline = count;
                churn.start();
                return;
            }
            console.log("Home objects, before and after 100 cycles", churn.baseline, count);
            Qt.exit(count > churn.baseline + 2 ? 10 : 0);
        }
    }
    // The self-test taps controls where the layout put them.
    function tapCenter(item) {
        if (!item)
            throw Error("no control to tap");
        const p = item.mapToItem(root.contentItem, item.width / 2, item.height / 2);
        board.drag(root, p.x, p.y, p.x, p.y);
    }
    // WCAG relative luminance of a colour composited over an opaque one.
    function luminance(c, under) {
        const channel = (fg, bg) => {
            const v = fg * c.a + bg * (1 - c.a);
            return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(c.r, under.r) + 0.7152 * channel(c.g, under.g) + 0.0722 * channel(c.b, under.b);
    }
    function contrast(fg, bg) {
        const a = luminance(fg, bg), b = luminance(bg, bg);
        return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
    }
    function findNamed(item, name) {
        if (item.objectName === name)
            return item;
        for (const child of item.children) {
            const found = findNamed(child, name);
            if (found)
                return found;
        }
        return null;
    }
    Timer {
        interval: 450
        running: board.testing && !board.browserFixture && !board.hasSailTube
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
                if (!statusBar.visible || statusBar.lockGlyph.visible || !statusBar.clockLabel.visible || statusBar.clockLabel.text !== (root.clockSet ? root.timeText : qsTr("Set clock")) || !board.checkFrame(root))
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
                root.tapCenter(quickSheet.item.muteButton);
                if (root.volume !== 0 || !quickSheet.item.muteButton.checked)
                    throw Error("mute tap");
                root.flushVolume();
                root.volume = 12;
                root.load();
                if (root.volume !== 0 || root.unmuted !== v + 5)
                    throw Error("mute restore");
                root.tapCenter(quickSheet.item.muteButton);
                if (root.volume !== v + 5 || quickSheet.item.muteButton.checked)
                    throw Error("unmute tap");
                root.setVolume(v);
                if (root.audioState || board.sound(1, 50))
                    throw Error("false audio readiness");
                console.log("PASS quick volume wheel, mute, MMKV restore and unmute");
                board.checkFrame(root);
                root.tapCenter(quickSheet.item.lockButton);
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
                root.tapCenter(quickSheet.item.cameraButton);
                if (root.quickOpen || root.page !== "Camera")
                    throw Error("quick camera");
                root.cameraReady = true;
                const flip = root.findNamed(cameraView.item, "switchCamera");
                if (!flip || flip.width < R1Theme.constants.touchTargetMinimum)
                    throw Error("camera switch size");
                root.tapCenter(flip);
                if (!root.frontCamera)
                    throw Error("camera switch front");
                root.tapCenter(flip);
                if (root.frontCamera)
                    throw Error("camera switch rear");
                root.timerIndex = 1;
                root.shutter();
                if (root.secondsLeft !== 3 || root.exposing)
                    throw Error("timer must defer capture");
                root.shutter();
                if (root.secondsLeft || root.exposing)
                    throw Error("timer cancellation");
                root.shutter();
                root.showQuick();
                if (root.secondsLeft)
                    throw Error("quick settings left a capture pending");
                root.quickOpen = false;
                root.timerIndex = 0;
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
                if (!root.typingTurn || canvas.width !== 604 || canvas.height !== 444 || canvas.rotation !== -90)
                    throw Error("typing orientation");
                const pos = editor.cursorPosition;
                root.dial(-1);
                if (editor.cursorPosition !== pos - 1)
                    throw Error("wheel cursor");
                root.dial(1);
                if (editor.cursorPosition !== pos)
                    throw Error("wheel return");
                const key = keyboard.mapToItem(root.contentItem, 30, 20);
                if (Math.abs(key.x - (root.margin + canvas.height - keyboard.height + 20)) > 1 || Math.abs(key.y - (root.margin + canvas.width - 30)) > 1)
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
                wheel.stepped(root.reverse ? -1 : 1);
                wheel.stepped(root.reverse ? -1 : 1);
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
                root.tapCenter(root.findNamed(tileLoader.item, "nextTiles"));
                if (tileLoader.item.sheet !== 1)
                    throw Error("tiles next");
                root.tapCenter(root.findNamed(tileLoader.item, "previousTiles"));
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
                root.tapCenter(root.findNamed(tileLoader.item, "close-Camera"));
                if (root.openApps.includes("Camera") || root.page || root.openApps[0] !== "Gallery")
                    throw Error("close tap failed");
                countdown.toggle(board.monotonic());
                board.checkFrame(root);
                root.tapCenter(closeAll);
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
                root.tapCenter(root.findNamed(tileLoader.item, "close-Clock"));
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
                const secondId = board.screenshot(root);
                const images = board.savedPhotos();
                if (!shotId || !secondId || images.length !== 2)
                    throw Error("gallery fixture");
                // Use stored pixels for both entries. A newer screenshot must
                // never replace the last camera capture in the thumbnail.
                root.photos = [images[0],
                    {
                        album: "Camera",
                        id: shotId,
                        path: "image://roll/" + shotId
                    }
                ];
                root.open("Camera");
                if (!cameraView.item || cameraView.width !== root.width || navigationButton.visible)
                    throw Error("camera viewport");
                const thumbnail = root.findNamed(cameraView.item, "roundedShot");
                if (!thumbnail || thumbnail.photoId !== shotId || thumbnail.status !== Image.Ready || !board.checkThumbnail(shotId))
                    throw Error("rounded camera thumbnail");
                root.reviewShot();
                if (root.page !== "Gallery" || root.preview !== shotId)
                    throw Error("last camera photo");
                root.dial(root.reverse ? 1 : -1);
                if (root.preview !== secondId)
                    throw Error("gallery wheel");
                root.stepPhoto(-1);
                if (root.preview !== secondId)
                    throw Error("gallery boundary");
                galleryView.item.showGrid();
                if (root.preview || galleryView.item.album !== "Screenshots" || galleryView.item.entries.length !== 1)
                    throw Error("gallery album grid");
                // Inverted physical direction still selects and opens a thumbnail.
                root.dial(root.reverse ? -1 : 1);
                root.dial(0);
                if (root.preview !== secondId)
                    throw Error("gallery grid wheel selection");
                root.stepPhoto(1);
                if (root.preview !== secondId)
                    throw Error("gallery crossed album boundary");
                galleryView.item.showGrid();
                galleryView.item.album = "";
                galleryView.item.clearWheelSelection();
                root.dial(root.reverse ? -1 : 1);
                root.dial(0);
                if (galleryView.item.album !== "Camera" || root.preview)
                    throw Error("gallery album wheel selection");
                root.open("");
                root.photos = [];
                if (!board.removePhoto(secondId) || board.savedPhotos().length !== 1 || !board.removePhoto(shotId) || board.savedPhotos().length !== 0)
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
                // Scale, contrast and names from R1Theme (audit F1 G1, G5, H4, L2, Q3, T2).
                const minimumTarget = 44 * R1Theme.constants.scaleFactor;
                if (R1Theme.constants.scaleFactor !== 1.125 || R1Theme.typography.sizeBody !== 19 || R1Theme.typography.sizeFootnote < 15)
                    throw Error("R1 scale");
                root.open("Clock");
                for (const control of [navigationButton, screenshotButton, root.findNamed(statusBar, "statusClockZone")])
                    if (!control || control.height < minimumTarget || control.width < minimumTarget)
                        throw Error("header target " + (control ? control.objectName || control.label : "missing"));
                root.goHome();
                if (!closeAll.visible || closeAll.height < minimumTarget || root.findNamed(tileLoader.item, "close-Clock").height < minimumTarget)
                    throw Error("tile targets");
                for (const surface of [R1Theme.colors.night, R1Theme.elevation.getSurface(3), R1Theme.elevation.getSurface(4)])
                    if (root.contrast(R1Theme.colors.onContent(0.4), surface) < 3 || root.contrast(R1Theme.colors.accent, surface) < 3 || root.contrast(R1Theme.colors.textSecondary, surface) < 4.5)
                        throw Error("contrast on " + surface);
                root.dismissAll();
                const cells = grid.children.filter(c => c.Accessible.role === Accessible.Button && c.Accessible.name);
                if (cells.length !== root.apps.length || cells.some(c => c.Accessible.name === "Shuri Browser"))
                    throw Error("grid names");
                root.open("Phone");
                if (!phoneView.item || root.lineState !== 0)
                    throw Error("Phone must be offline in the host test");
                root.dial(root.reverse ? -1 : 1);
                root.dial(0);
                if (phoneView.item.digits !== "1")
                    throw Error("Phone wheel");
                root.dismiss("Phone");
                root.open("Hub");
                if (!hubView.item)
                    throw Error("Hub mount");
                root.dismiss("Hub");
                root.open("");
                console.log("PASS R1Theme scale, 3:1 control edges and accessible Home grid");
                churn.start();
            } catch (e) {
                console.error(e);
                Qt.exit(9);
            }
        }
    }
}
