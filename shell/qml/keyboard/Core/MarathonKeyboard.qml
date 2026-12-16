pragma ComponentBehavior: Bound

import MarathonOS.Shell 1.0
import QtQuick
import "../../core/FoldLayout.js" as FoldLayout

Rectangle {
    id: keyboard

    property bool active: false
    property bool compactKeys: false
    property real leftEdge: 0
    property real rightEdge: 0
    property bool preferJoined: false
    readonly property var banks: FoldLayout.keyBanks(width, Constants.scaleFactor, leftEdge, rightEdge, compactKeys, preferJoined)
    readonly property bool adaptive: currentLayout === "dynamic" || currentLayout === "symbols" || (banks.split && ["qwerty", "email", "url"].indexOf(currentLayout) !== -1)
    readonly property real usableWidth: leftEdge && !adaptive ? leftEdge : width
    readonly property real barWidth: leftEdge ? leftEdge : usableWidth
    property string currentLayout: "dynamic"
    property bool shifted: false
    property bool capsLock: false
    property string currentWord: ""
    // Hints of the field being typed into; search, password, URL and number fields opt out of composing.
    property int fieldHints: 0
    readonly property bool fieldWantsPlainInput: (fieldHints & (Qt.ImhNoPredictiveText | Qt.ImhSensitiveData | Qt.ImhHiddenText | Qt.ImhUrlCharactersOnly | Qt.ImhEmailCharactersOnly | Qt.ImhDigitsOnly | Qt.ImhFormattedNumbersOnly | Qt.ImhDialableCharactersOnly)) !== 0
    property var currentPredictions: []
    property real lastSpaceTime: 0
    property real lastShiftTime: 0
    readonly property string sentenceEndingPunctuation: "!.?"
    property InputContext inputContext
    property bool showLanguageSelector: false
    property string lastCorrectedWord: ""
    property string lastOriginalWord: ""
    property bool canUndoAutoCorrect: false
    property string recentContext: ""
    // The space after an accepted prediction, which punctuation moves past.
    property bool autoSpaced: false
    readonly property string weakSpacePunctuation: ".,!?;:"
    // The last character the keyboard typed, or "" when it does not know what the cursor follows.
    // It decides capitals over the field's report, which can lag behind fast typing.
    property string lastTyped: ""

    signal layoutChanged(string layout)
    signal dismissRequested

    function handleKeyPress(text) {
        var movedSpace = keyboard.autoSpaced && keyboard.weakSpacePunctuation.indexOf(text) !== -1 && inputContextInstance.replaceTextBeforeCursor(" ", text + " ");
        keyboard.autoSpaced = false;
        keyboard.canUndoAutoCorrect = false;
        if (!movedSpace) {
            keyboard.currentWord += text;
            inputContextInstance.insertText(text);
        }
        keyboard.lastTyped = text.slice(-1);
        if (inputContextInstance.shouldShowPredictions)
            updatePredictions();
        else
            keyboard.currentPredictions = [];
        if (keyboard.sentenceEndingPunctuation.indexOf(text) !== -1 && inputContextInstance.shouldAutoCapitalize) {
            if (!keyboard.capsLock) {
                keyboard.shifted = true;
                keyboard.currentWord = "";
            }
            return;
        }
        if (text === "," || (inputContextInstance.inputMode === "text" && !inputContextInstance.isWordText(text)))
            keyboard.currentWord = "";

        if (keyboard.shifted && !keyboard.capsLock && inputContextInstance.shouldAutoCapitalize)
            keyboard.shifted = false;
    }

    function handleBackspace() {
        keyboard.autoSpaced = false;
        keyboard.lastTyped = "";
        if (keyboard.canUndoAutoCorrect && keyboard.currentWord.length === 0) {
            keyboard.canUndoAutoCorrect = false;
            var undone = inputContextInstance.replaceTextBeforeCursor(keyboard.lastCorrectedWord + " ", keyboard.lastOriginalWord + " ");
            keyboard.lastOriginalWord = "";
            keyboard.lastCorrectedWord = "";
            if (undone)
                return;
        }
        keyboard.canUndoAutoCorrect = false;
        inputContextInstance.handleBackspace();
        if (keyboard.currentWord.length > 0) {
            keyboard.currentWord = keyboard.currentWord.slice(0, -1);
            if (keyboard.currentWord.length === 0)
                keyboard.currentPredictions = [];
            else
                updatePredictions();
        }
    }

    function handleSpace() {
        var now = Date.now();
        var isDoubleTap = (now - keyboard.lastSpaceTime < 300) && keyboard.currentWord.length === 0;
        keyboard.autoSpaced = false;
        if (isDoubleTap && inputContextInstance.shouldAutoCapitalize && inputContextInstance.insertDoubleSpacePeriod()) {
            keyboard.canUndoAutoCorrect = false;
            keyboard.shifted = true;
            keyboard.lastSpaceTime = 0;
            keyboard.recentContext = "";
            keyboard.lastTyped = ".";
            return;
        }
        var wordToAdd = "";
        if (keyboard.currentWord.length > 0) {
            var originalWord = keyboard.currentWord;
            if (inputContextInstance.shouldAutoCorrect) {
                var correctedWord = Dictionary.correct(originalWord);
                if (correctedWord !== originalWord && inputContextInstance.replaceCurrentWord(correctedWord)) {
                    Dictionary.learnWord(correctedWord);
                    keyboard.lastOriginalWord = originalWord;
                    keyboard.lastCorrectedWord = correctedWord;
                    keyboard.canUndoAutoCorrect = true;
                    wordToAdd = correctedWord;
                } else {
                    Dictionary.learnWord(originalWord);
                    keyboard.canUndoAutoCorrect = false;
                    wordToAdd = originalWord;
                }
            } else {
                keyboard.canUndoAutoCorrect = false;
                wordToAdd = originalWord;
            }
            keyboard.currentWord = "";
        }
        if (wordToAdd.length > 0) {
            var contextWords = keyboard.recentContext.trim().split(" ").filter(function (w) {
                return w.length > 0;
            });
            contextWords.push(wordToAdd.toLowerCase());
            if (contextWords.length > 2)
                contextWords = contextWords.slice(-2);

            keyboard.recentContext = contextWords.join(" ");
        }
        inputContextInstance.insertText(" ");
        if (!keyboard.capsLock && inputContextInstance.shouldAutoCapitalize && atSentenceStart())
            keyboard.shifted = true;
        keyboard.lastSpaceTime = now;
        updatePredictions();
    }

    function handleEnter() {
        if (keyboard.currentWord.length > 0) {
            Dictionary.learnWord(keyboard.currentWord);
            keyboard.currentWord = "";
        }
        if (!keyboard.capsLock && inputContextInstance.shouldAutoCapitalize)
            keyboard.shifted = true;

        keyboard.canUndoAutoCorrect = false;
        keyboard.autoSpaced = false;
        keyboard.lastTyped = "";
        inputContextInstance.handleEnter();
    }

    function handleShift() {
        var now = Date.now();
        var isDoubleTap = (now - keyboard.lastShiftTime < 300);
        if (keyboard.capsLock) {
            keyboard.capsLock = false;
            keyboard.shifted = false;
        } else if (isDoubleTap && keyboard.shifted) {
            keyboard.capsLock = true;
            keyboard.shifted = true;
        } else {
            keyboard.shifted = !keyboard.shifted;
        }
        keyboard.lastShiftTime = now;
    }

    function acceptPrediction(word) {
        var typed = keyboard.currentWord;
        if (typed.length === 0) {
            inputContextInstance.insertText(word + " ");
        } else if (!inputContextInstance.replaceCurrentWord(word + " ")) {
            // A field that reports no surrounding text can only be completed.
            if (!word.startsWith(typed))
                return;
            inputContextInstance.insertText(word.slice(typed.length) + " ");
        }
        keyboard.canUndoAutoCorrect = false;
        keyboard.autoSpaced = true;
        keyboard.lastTyped = word.slice(-1);
        Dictionary.learnWord(word);
        keyboard.currentWord = "";
        keyboard.currentPredictions = [];
        if (!keyboard.capsLock && inputContextInstance.shouldAutoCapitalize && atSentenceStart())
            keyboard.shifted = true;
    }

    function atSentenceStart() {
        if (keyboard.lastTyped !== "")
            return keyboard.sentenceEndingPunctuation.indexOf(keyboard.lastTyped) !== -1;
        return inputContextInstance.atSentenceStart();
    }

    function updatePredictions() {
        if (keyboard.currentWord.length === 0) {
            var phrasePreds = Dictionary.getPhraseCompletions(keyboard.recentContext);
            if (phrasePreds.length > 0) {
                keyboard.currentPredictions = phrasePreds.slice(0, 5);
                return;
            }
            keyboard.currentPredictions = [];
            return;
        }
        var isEmail = inputContextInstance.inputMode === "email";
        var isUrl = inputContextInstance.inputMode === "url";
        if (isEmail || isUrl) {
            if (DomainSuggestions.shouldShowDomainSuggestions(keyboard.currentWord, isEmail, isUrl)) {
                var domainSugs = DomainSuggestions.getSuggestions(keyboard.currentWord, isEmail);
                if (domainSugs.length > 0) {
                    keyboard.currentPredictions = domainSugs;
                    return;
                }
            }
        }
        if (inputContextInstance.shouldShowPredictions) {
            Dictionary.predict(keyboard.currentWord);
            keyboard.currentPredictions = Dictionary.cachedPredictions;
        } else {
            keyboard.currentPredictions = [];
        }
    }

    function updateCurrentWord() {
        updatePredictions();
    }

    function show() {
        keyboard.active = true;
        inputContextInstance.detectInputMode();
        if (inputContextInstance.shouldAutoCapitalize)
            keyboard.shifted = true;
        else
            keyboard.shifted = false;
    }

    // App fields commit their hints after the keyboard opens, and switching fields keeps it open.
    // Qt's text-input v2 reports the hints as changed on every commit, so only a real change counts.
    function refreshFieldHints() {
        var hints = typeof InputMethodEngine !== "undefined" ? InputMethodEngine.focusHints() : 0;
        if (hints === keyboard.fieldHints)
            return;
        keyboard.fieldHints = hints;
        keyboard.lastTyped = "";
        inputContextInstance.detectInputMode();
        if (!keyboard.capsLock && keyboard.currentWord === "")
            keyboard.shifted = inputContextInstance.shouldAutoCapitalize;
    }

    function hide() {
        keyboard.active = false;
        keyboard.showLanguageSelector = false;
        keyboard.currentWord = "";
        keyboard.currentPredictions = [];
        keyboard.recentContext = "";
        keyboard.shifted = false;
        keyboard.capsLock = false;
        keyboard.canUndoAutoCorrect = false;
        keyboard.lastOriginalWord = "";
        keyboard.lastCorrectedWord = "";
        keyboard.lastSpaceTime = 0;
        keyboard.autoSpaced = false;
        keyboard.lastTyped = "";
    }

    function clear() {
        keyboard.currentWord = "";
        keyboard.currentPredictions = [];
    }

    width: parent ? parent.width : 0
    implicitHeight: mainColumn.implicitHeight
    height: active ? implicitHeight : 0
    color: MColors.keyboardBackground
    onActiveChanged: {
        if (active) {
            keyboard.fieldHints = typeof InputMethodEngine !== "undefined" ? InputMethodEngine.focusHints() : 0;
            show();
        } else {
            keyboard.currentWord = "";
            keyboard.currentPredictions = [];
            keyboard.recentContext = "";
            keyboard.shifted = false;
            keyboard.capsLock = false;
            keyboard.canUndoAutoCorrect = false;
            keyboard.lastOriginalWord = "";
            keyboard.lastCorrectedWord = "";
            keyboard.lastSpaceTime = 0;
            keyboard.autoSpaced = false;
            keyboard.lastTyped = "";
        }
    }
    onCurrentLayoutChanged: {
        if (!capsLock)
            shifted = false;
    }
    onCurrentWordChanged: {
        if (currentWord.length === 0)
            currentPredictions = [];
    }

    Connections {
        function onCachedPredictionsChanged() {
            if (inputContextInstance.shouldShowPredictions && keyboard.currentWord === Dictionary.lastPredictionPrefix)
                keyboard.currentPredictions = Dictionary.cachedPredictions;
        }

        target: Dictionary
    }

    Column {
        id: mainColumn

        width: keyboard.usableWidth
        spacing: 0

        Item {
            width: keyboard.usableWidth
            height: Math.round((keyboard.compactKeys ? 38 : 46) * Constants.scaleFactor)

            PredictionBar {
                anchors.left: parent.left
                width: Math.min(keyboard.barWidth, editingKeys.x)
                anchors.verticalCenter: parent.verticalCenter
                currentWord: keyboard.currentWord
                predictions: keyboard.currentPredictions
                onPredictionSelected: word => keyboard.acceptPrediction(word)
            }

            Row {
                id: editingKeys

                anchors.right: parent.right
                height: parent.height
                spacing: Math.round(4 * Constants.scaleFactor)

                Repeater {
                    model: keyboard.banks.split && keyboard.adaptive ? 2 : 0

                    Key {
                        required property int index

                        width: Math.min(keyboard.banks.second / 2 - editingKeys.spacing, Math.round(54 * Constants.scaleFactor))
                        height: editingKeys.height
                        iconName: index ? "arrow-right" : "arrow-left"
                        autoRepeat: true
                        Accessible.name: index ? qsTr("Move right") : qsTr("Move left")
                        Accessible.role: Accessible.Button
                        Accessible.onPressAction: clicked()
                        onClicked: inputContextInstance.sendCursorKey(index ? Qt.Key_Right : Qt.Key_Left)
                    }
                }

                Key {
                    width: Math.round(56 * Constants.scaleFactor)
                    height: editingKeys.height
                    visible: keyboard.banks.optional && keyboard.currentLayout === "dynamic"
                    iconName: keyboard.banks.split ? "keyboard" : "columns"
                    Accessible.name: keyboard.banks.split ? qsTr("Join keyboard") : qsTr("Split keyboard")
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction: clicked()
                    onClicked: keyboard.preferJoined = !keyboard.preferJoined
                }
            }
        }

        Item {
            id: keyboardLayoutContainer

            property var layoutMap: {
                "qwerty": qwertyLayout,
                "dynamic": dynamicLayout,
                "symbols": symbolLayout,
                "email": emailLayout,
                "url": urlLayout,
                "number": numberLayout,
                "phone": phoneLayout,
                "emoji": emojiLayout,
                "terminal": terminalLayout
            }

            width: parent.width
            height: implicitHeight
            implicitHeight: keyboard.adaptive ? dynamicLayout.implicitHeight : layoutMap[keyboard.currentLayout].implicitHeight
            visible: keyboard.active

            QwertyLayout {
                id: qwertyLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: !keyboard.adaptive && keyboard.currentLayout === "qwerty"
                shifted: keyboard.shifted
                capsLock: keyboard.capsLock
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onShiftClicked: {
                    keyboard.handleShift();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
                onLanguageSwitchClicked: {
                    keyboard.showLanguageSelector = true;
                }
            }

            SymbolLayout {
                id: symbolLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: !keyboard.adaptive && keyboard.currentLayout === "symbols"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            EmailLayout {
                id: emailLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: !keyboard.adaptive && keyboard.currentLayout === "email"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            UrlLayout {
                id: urlLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: !keyboard.adaptive && keyboard.currentLayout === "url"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            NumberLayout {
                id: numberLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: keyboard.currentLayout === "number"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            PhoneLayout {
                id: phoneLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: keyboard.currentLayout === "phone"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            EmojiLayout {
                id: emojiLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: keyboard.currentLayout === "emoji"
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
            }

            TerminalLayout {
                id: terminalLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: keyboard.currentLayout === "terminal"
                shifted: keyboard.shifted
                capsLock: keyboard.capsLock
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onShiftClicked: {
                    keyboard.handleShift();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
                onCursorKeyClicked: function (key) {
                    inputContextInstance.sendCursorKey(key);
                }
            }

            DynamicLayout {
                id: dynamicLayout

                anchors.fill: parent
                anchors.margins: 0
                visible: keyboard.adaptive
                banks: keyboard.banks
                compactKeys: keyboard.compactKeys
                mode: keyboard.currentLayout
                fallbackRows: [qwertyLayout.row1Keys, qwertyLayout.row2Keys, qwertyLayout.row3Keys]
                symbolRows: [symbolLayout.row1Keys, symbolLayout.row2Keys, symbolLayout.row3Keys]
                shifted: keyboard.shifted
                capsLock: keyboard.capsLock
                onKeyClicked: function (text) {
                    keyboard.handleKeyPress(text);
                }
                onBackspaceClicked: {
                    keyboard.handleBackspace();
                }
                onEnterClicked: {
                    keyboard.handleEnter();
                }
                onShiftClicked: {
                    keyboard.handleShift();
                }
                onSpaceClicked: {
                    keyboard.handleSpace();
                }
                onLayoutSwitchClicked: function (layout) {
                    keyboard.currentLayout = layout === "qwerty" || layout === "dynamic" ? inputContextInstance.recommendedLayout : layout;
                }
                onDismissClicked: {
                    keyboard.dismissRequested();
                }
                onLanguageSwitchClicked: {
                    keyboard.showLanguageSelector = !keyboard.showLanguageSelector;
                }
            }
        }

        LanguageSelector {
            id: languageSelector

            width: keyboard.barWidth
            visible: keyboard.showLanguageSelector
            onDismissed: {
                keyboard.showLanguageSelector = false;
            }
        }
    }

    inputContext: InputContext {
        id: inputContextInstance
        keyboard: keyboard
        autoCapitalizeEnabled: SettingsManagerCpp.keyboardAutoCapitalize && !(keyboard.fieldHints & Qt.ImhNoAutoUppercase) && !keyboard.fieldWantsPlainInput
        autoCorrectEnabled: SettingsManagerCpp.keyboardAutoCorrection && !keyboard.fieldWantsPlainInput
        predictionsEnabled: SettingsManagerCpp.keyboardPredictiveText && !keyboard.fieldWantsPlainInput

        onTextInserted: function (text) {
            if (text === " " || text === "\n")
                keyboard.currentWord = "";
        }
        onBackspacePressed: {
            keyboard.updateCurrentWord();
        }
        onRecommendedLayoutChanged: {
            if (keyboard.active && recommendedLayout !== keyboard.currentLayout)
                keyboard.currentLayout = recommendedLayout;
        }
    }

    Behavior on height {
        NumberAnimation {
            duration: 100
            easing.type: Easing.OutCubic
        }
    }
}
