#pragma once
#include "journal.h"
#include "MMKV.h"
#include <QDataStream>
#include <QDateTime>
#include <QQuickImageProvider>
#include <QFileInfo>
#include <QMutex>

// Bound the R1 preview roll independently of notes and preferences.
// Each record contains its own index metadata and pixel bytes.
class Roll final : public QQuickImageProvider {
    QMutex mutex;
    Journal *journal=nullptr;
    MMKV *db=nullptr;
    struct Entry { int slot; bool screenshot; qint64 timestamp; };
    QMap<int,Entry> items;
    int serial=0;
    static std::string key(int slot) { return "image."+std::to_string(slot); }
    static constexpr quint32 magic=0x4d524731;
    static constexpr int header=24;
    static constexpr int maxBytes=header+480*640*4;
    QImage read(int slot, int &id, Entry &entry, bool pixels) {
        auto bytes=db->getBytes(key(slot));
        if(bytes.length()<header || bytes.length()>maxBytes) return {};
        auto data=QByteArray::fromRawData(static_cast<const char*>(bytes.getPtr()),int(bytes.length()));
        QDataStream stream(data);
        quint32 tag,kind;
        qint32 number;
        quint16 width,height;
        qint64 stamp;
        stream>>tag>>number>>kind>>stamp>>width>>height;
        if(stream.status()!=QDataStream::Ok || tag!=magic || number<=0 || kind>1 ||
           !width || !height || width>640 || height>640 || data.size()!=header+width*height*4) return {};
        entry={slot,kind!=0,stamp};
        id=number;
        if(!pixels) return {};
        return QImage(reinterpret_cast<const uchar*>(data.constData()+header),width,height,width*4,
                      QImage::Format_RGBA8888).copy();
    }
public:
    Roll():QQuickImageProvider(QQuickImageProvider::Image){}
    ~Roll() override { if(db) db->close(); }
    bool open(const QString &root,Journal *volume=nullptr) {
        journal=volume;
        QMutexLocker lock(&mutex);
        if(db) return true;
        const QFileInfo f(root+"/marathon.roll"), c(f.filePath()+".crc");
        if(f.isSymLink() || c.isSymLink() || f.exists()!=c.exists() ||
           (f.exists() && (f.size()<4 || f.size()>32*1024*1024 || c.size()<128 ||
                           c.size()>65536 || !MMKV::isFileValid("marathon.roll")))) return false;
        MMKVConfig cfg;
        cfg.itemSizeLimit=maxBytes+64;
        db=MMKV::mmkvWithID("marathon.roll",cfg);
        if(!db || !db->totalSize()) return false;
        for(int slot=0;slot<4;++slot) {
            if(journal) {
                auto &v=journal->restored[slot+1];
                if(v.isEmpty()) db->removeValueForKey(key(slot));
                else if(!db->set(mmkv::MMBuffer(v.data(),v.size(),mmkv::MMBufferNoCopy),key(slot))) return false;
                v.clear();
            }
            if(!db->containsKey(key(slot))) continue;
            int id=0;
            Entry entry{};
            read(slot,id,entry,false);
            if(!id || items.contains(id)) {
                items.clear(); db->close(); db=nullptr; return false;
            }
            items.insert(id,entry);
            serial=qMax(serial,id);
        }
        return true;
    }
    QVariantList index() {
        QMutexLocker lock(&mutex);
        QVariantList result;
        for(auto it=items.cbegin();it!=items.cend();++it)
            result.prepend(QVariantMap{{"id",it.key()},{"timestamp",it->timestamp},
                {"album",it->screenshot?"Screenshots":"Camera"},
                {"path",QStringLiteral("image://roll/")+QString::number(it.key())}});
        return result;
    }
    int add(const QImage &image,bool screenshot=false) {
        QMutexLocker lock(&mutex);
        if(!db || image.isNull() || image.width()>640 || image.height()>640 ||
           items.size()>=4 || serial==INT_MAX) return 0;
        int slot=0;
        while(slot<4 && db->containsKey(key(slot))) ++slot;
        if(slot==4) return 0;
        const auto rgba=image.convertToFormat(QImage::Format_RGBA8888);
        if(rgba.isNull() || rgba.sizeInBytes()>maxBytes-header) return 0;
        QByteArray data;
        QDataStream stream(&data,QIODevice::WriteOnly);
        const auto stamp=QDateTime::currentMSecsSinceEpoch();
        stream<<magic<<qint32(serial+1)<<quint32(screenshot)<<stamp<<quint16(rgba.width())<<quint16(rgba.height());
        for(int row=0;row<rgba.height();++row)
            stream.writeRawData(reinterpret_cast<const char*>(rgba.constScanLine(row)),rgba.width()*4);
        if(stream.status()!=QDataStream::Ok ||
           !db->set(mmkv::MMBuffer(data.data(),data.size(),mmkv::MMBufferNoCopy),key(slot))) return 0;
        db->sync();
        if(journal && !journal->save(slot+1,data)) {
            db->removeValueForKey(key(slot));
            return 0;
        }
        items.insert(++serial,{slot,screenshot,stamp});
        return serial;
    }
    bool erase(int id) {
        QMutexLocker lock(&mutex);
        if(!db || !items.contains(id)) return false;
        const auto slot=items.value(id).slot;
        if(journal && !journal->save(slot+1,{})) return false;
        if(!db->removeValueForKey(key(slot))) return false;
        db->sync(); items.remove(id); return true;
    }
    QImage requestImage(const QString &name,QSize *size,const QSize &wanted) override {
        QMutexLocker lock(&mutex);
        const int id=name.toInt();
        if(!db || !items.contains(id)) return {};
        int stored=0;
        Entry entry{};
        auto image=read(items.value(id).slot,stored,entry,true);
        if(stored!=id || image.isNull()) return {};
        if(size) *size=image.size();
        return wanted.isValid()?image.scaled(wanted,Qt::KeepAspectRatio):image;
    }
};
