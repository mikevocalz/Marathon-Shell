pragma Singleton
import QtQml

QtObject {
    property string callState: "idle"
    property string activeNumber: ""
    property bool hasModem: true
    property bool muted: false
    property bool speaker: false
    // [{number, state, incoming, answeredMs, multiparty}], the one in front first.
    property string calls: "[]"
    property var log: []

    signal incomingCall(string number)
    signal callFailed(string reason)
    signal callActionFailed
    signal ussdReply(string text, bool waiting)
    signal ussdFailed(string reason)

    function reset() {
        callState = "idle";
        activeNumber = "";
        hasModem = true;
        muted = false;
        speaker = false;
        calls = "[]";
        log = [];
    }
    function record(entry) {
        log = log.concat([entry]);
    }
    function setState(s) {
        callState = s;
    }
    function dial(number) {
        record("dial:" + number);
        activeNumber = number;
    }
    function dialEmergency(number) {
        record("emergency:" + number);
        activeNumber = number;
    }
    function sendUssd(code) {
        record("ussd:" + code);
    }
    function respondUssd(text) {
        record("ussd-respond:" + text);
    }
    function cancelUssd() {
        record("ussd-cancel");
    }
    function answer() {
        record("answer");
    }
    function hangup() {
        record("hangup");
    }
    function setCalls(list) {
        calls = JSON.stringify(list);
    }
    function holdCall() {
        record("hold");
    }
    function mergeCalls() {
        record("merge");
    }
    function sendDTMF(digit) {
        record("dtmf:" + digit);
    }
    function isCallMuted() {
        return muted;
    }
    function isSpeakerphoneOn() {
        return speaker;
    }
    function setCallMuted(on) {
        muted = on;
        record("mute:" + on);
    }
    function setSpeakerphone(on) {
        speaker = on;
        record("speaker:" + on);
    }
}
