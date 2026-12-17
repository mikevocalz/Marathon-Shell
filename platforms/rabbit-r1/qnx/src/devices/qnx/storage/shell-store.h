#pragma once
#include "journal.h"
#include "MMKV.h"
#include <QObject>
#include <QDir>
#include <QJsonDocument>
#include <QFileInfo>
#include <sys/stat.h>
#include <unistd.h>

// Single writer. No JS-provided filenames, shared namespaces or arbitrary keys.
class ShellStore final : public QObject {
    Q_OBJECT
    Journal *journal=nullptr;
    MMKV *db = nullptr;
    static constexpr int limit = 128 * 1024;
public:
    explicit ShellStore(QObject *owner) : QObject(owner) {}
    ~ShellStore() override { if (db) db->close(); }
    bool open(const QString &root,Journal *volume=nullptr) {
        journal=volume;
        if (db) return true;
        const std::string name = "marathon.shell";
        const QString file = root + "/marathon.shell";
        const QFileInfo data(file), crc(file + ".crc");
        if (data.isSymLink() || crc.isSymLink() || data.exists() != crc.exists()) return false;
        if (data.exists() && (data.size()<4 || data.size()>4*1024*1024 ||
                             crc.size()<128 || crc.size()>65536)) return false;
        MMKV::initializeMMKV(root.toStdString(), MMKVLogError);
        if (data.exists() && !MMKV::isFileValid(name)) return false;
        MMKVConfig config;
        config.enableCompareBeforeSet = true;
        config.itemSizeLimit = limit+64;
        config.expectedCapacity = 256*1024;
        db = MMKV::mmkvWithID(name,config);
        if(!db || !db->totalSize()) return false;
        if(journal) {
            const auto &v=journal->restored[0];
            if(v.isEmpty()) db->removeValueForKey("state");
            else if(!QJsonDocument::fromJson(v).isObject() || !db->set(v.toStdString(),"state")) return false;
            db->sync();
        }
        return true;
    }
    Q_INVOKABLE QString getString(const QString &key) {
        if (!db || key!="state") return {};
        std::string value;
        if (db->getString("state",value)) return QString::fromStdString(value);
        if (db->containsKey("state")) return {};
        return QStringLiteral(R"({"version":1,"notes":[],"nextId":1,"events":[],"format":"12h"})");
    }
    Q_INVOKABLE bool set(const QString &key,const QString &value) {
        if (!db || key!="state") return false;
        const auto bytes=value.toUtf8();
        if (bytes.size()>limit || !QJsonDocument::fromJson(bytes).isObject()) return false;
        if(journal && !journal->healthy()) return false;
        const auto previous=journal?getString(key):QString();
        if (!db->set(bytes.toStdString(),"state")) return false;
        db->sync();
        if(getString(key)!=value) return false;
        if(!journal || journal->save(0,bytes)) return true;
        db->set(previous.toStdString(),"state");
        db->sync();
        return false;
    }
    Q_INVOKABLE void checkContentChanged() { if (db) db->checkContentChanged(); }
    Q_INVOKABLE void trim() { if (db) db->trim(); }
};
