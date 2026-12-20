#include "BrowserData.h"

#ifdef HAVE_WEBENGINE
#include <QtWebEngineQuick/QQuickWebEngineProfile>
#include <QtWebEngineCore/QWebEngineCookieStore>
#endif

BrowserData::BrowserData(QObject *parent)
    : QObject(parent) {}

BrowserData *BrowserData::create(QQmlEngine *qmlEngine, QJSEngine *jsEngine) {
    Q_UNUSED(qmlEngine)
    Q_UNUSED(jsEngine)
    return new BrowserData();
}

bool BrowserData::clearCookiesAndCache(QObject *webEngineProfileObject) {
#ifdef HAVE_WEBENGINE
    auto *profile = qobject_cast<QQuickWebEngineProfile *>(webEngineProfileObject);
    if (!profile)
        return false;

    if (auto *store = profile->cookieStore()) {
        store->deleteSessionCookies();
        store->deleteAllCookies();
    }

    profile->clearHttpCache();
    return true;
#else
    Q_UNUSED(webEngineProfileObject)
    return false;
#endif
}

#ifdef SHURI_FABRIC
QObject *mountMarathonBrowser(QQuickItem *root);
void     releaseMarathonBrowser(QObject *bar);
bool     syncMarathonBrowser(QObject *bar, const QVariantMap &snapshot);
#endif

bool BrowserData::searchAvailable() const {
#ifdef SHURI_FABRIC
    return true;
#else
    return false;
#endif
}

QObject *BrowserData::mountSearch(QQuickItem *root) {
#ifdef SHURI_FABRIC
    return mountMarathonBrowser(root);
#else
    Q_UNUSED(root)
    return nullptr;
#endif
}

void BrowserData::releaseSearch(QObject *surface) {
#ifdef SHURI_FABRIC
    releaseMarathonBrowser(surface);
#else
    Q_UNUSED(surface)
#endif
}

bool BrowserData::updateSearch(QObject *surface, const QVariantMap &snapshot) {
#ifdef SHURI_FABRIC
    return syncMarathonBrowser(surface, snapshot);
#else
    Q_UNUSED(surface)
    Q_UNUSED(snapshot)
    return false;
#endif
}
