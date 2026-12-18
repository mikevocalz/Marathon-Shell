#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QRegularExpression>
#include <QSet>

// MMKV and the two journal banks are ordinary application storage. Only
// fields owned by this version of the shell may cross this boundary.
namespace PublicState {
inline bool bookmark(const QString &text) {
    const QUrl url(text, QUrl::StrictMode);
    static const QRegularExpression privatePath(
        QStringLiteral("(?:^|[/;])(?:oauth2?|callback|reset-password|magic-link|token|access_token|session|jsessionid)(?:[/=;]|$)"),
        QRegularExpression::CaseInsensitiveOption);
    return !privatePath.match(url.path(QUrl::FullyDecoded)).hasMatch() && url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == "https" || url.scheme() == "http")
        && !url.hasQuery() && !url.hasFragment() && text.size() <= 2048;
}

inline bool rows(const QJsonValue &value, const QStringList &keys, bool links = false) {
    if (value.isUndefined()) return true;
    if (!value.isArray()) return false;
    const auto records = value.toArray();
    for (const auto &record : records) {
        if (!record.isObject()) return false;
        const auto fields = record.toObject();
        if (links && !bookmark(fields.value("url").toString())) return false;
        for (auto it = fields.begin(); it != fields.end(); ++it) {
            if (!keys.contains(it.key()) || it.value().isObject()) return false;
            if (it.value().isArray()) {
                if (it.key() != "repeat") return false;
                const auto days = it.value().toArray();
                for (const auto &day : days) if (!day.isDouble()) return false;
            }
        }
    }
    return true;
}

inline bool browserEntries(const QJsonValue &value, int limit, bool shortcut = false) {
    if (!value.isArray()) return false;
    const auto entries = value.toArray();
    if (entries.size() > limit) return false;
    for (const auto &entry : entries) {
        const auto item = entry.toObject();
        const auto url = item.value("url").toString();
        if (item.size() != (shortcut ? 2 : 3) || !bookmark(url) ||
            !item.value("title").isString() || item.value("title").toString().size() > (shortcut ? 32 : 96)) return false;
        if (shortcut ? url.size() > 512 : item.value("timestamp").toInteger(-1) < 0) return false;
    }
    return true;
}

// A tab stores its committed URL once, at history[index]. There is no key for
// an editor draft, private flag, thumbnail, pending request or closed tab.
inline bool browserState(const QJsonValue &value) {
    if (value.isUndefined()) return true;
    const auto browser = value.toObject();
    if (browser.size() != 5 || browser.value("v").toInt() != 1 ||
        !browserEntries(browser.value("history"), 48) || !browserEntries(browser.value("shortcuts"), 12, true) ||
        !browser.value("tabs").isArray()) return false;
    const auto tabs = browser.value("tabs").toArray();
    const int active = browser.value("active").toInt(-1);
    if (tabs.size() > 8 || active < 0 || (tabs.isEmpty() ? active != 0 : active >= tabs.size())) return false;
    QSet<int> ids;
    for (const auto &row : tabs) {
        const auto t = row.toObject();
        const int id = t.value("id").toInt();
        const int scroll = t.value("scroll").toInt(-1);
        if (t.size() != 5 || id <= 0 || ids.contains(id) || scroll < 0 || scroll > 16777215 ||
            !t.value("title").isString() || t.value("title").toString().size() > 96 ||
            !t.value("history").isArray()) return false;
        ids.insert(id);
        const auto trail = t.value("history").toArray();
        const int index = t.value("index").toInt(-2);
        if (trail.isEmpty()) {
            if (index != -1 || scroll != 0 || !t.value("title").toString().isEmpty()) return false;
        } else if (trail.size() > 24 || index < 0 || index >= trail.size()) return false;
        for (const auto &address : trail) if (!bookmark(address.toString())) return false;
    }
    return true;
}

inline bool allowed(const QByteArray &data) {
    const auto doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) return false;
    const auto state = doc.object();
    static const QStringList scalarKeys = {"version", "nextId", "format", "volume", "unmuted",
        "reverse", "dockedMode", "delayIndex", "doubleChoice", "tripleChoice", "snooze"};
    for (auto it = state.begin(); it != state.end(); ++it) {
        const auto key = it.key();
        if (key == "browser" || key == "notes" || key == "events" || key == "alarms" || key == "bookmarks") continue;
        if (!scalarKeys.contains(key) || it.value().isArray() || it.value().isObject()) return false;
    }
    return browserState(state.value("browser"))
        && rows(state.value("notes"), {"id","title","content","timestamp"})
        && rows(state.value("events"), {"date","title","allDay","time"})
        && rows(state.value("alarms"), {"time","repeat","enabled","due"})
        && rows(state.value("bookmarks"), {"url","title","timestamp"}, true);
}
}
