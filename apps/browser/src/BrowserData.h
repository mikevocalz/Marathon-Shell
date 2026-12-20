#pragma once

#include <QObject>
#include <QQuickItem>
#include <QVariantMap>
#include <QtQml/QQmlEngine>
#include <QtQml/QJSEngine>
#include <QtQml/qqmlregistration.h>

class BrowserData : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool searchAvailable READ searchAvailable CONSTANT)

  public:
    explicit BrowserData(QObject *parent = nullptr);

    static BrowserData  *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    bool                 searchAvailable() const;
    Q_INVOKABLE QObject *mountSearch(QQuickItem *root);
    Q_INVOKABLE void     releaseSearch(QObject *surface);
    Q_INVOKABLE bool     updateSearch(QObject *surface, const QVariantMap &snapshot);
    Q_INVOKABLE bool     clearCookiesAndCache(QObject *webEngineProfileObject);
};
