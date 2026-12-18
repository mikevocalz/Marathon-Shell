#include "shell-store.h"
#include "roll.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QProcess>
#include <cstdio>
#ifdef R1_MODEL_MMIO
extern "C" {
void *r1_test_open(void *,size_t);
int r1_test_read(void *,uint32_t,void *);
int r1_test_write(void *,uint32_t,const void *);
}
#endif
static int check(const QString &dir,const QString &phase,Journal *j=nullptr) {
    ShellStore store(nullptr);
    if(phase=="corrupt") return store.open(dir)?16:0;
    if(!store.open(dir,j)) return 1;
    Roll photos;
    if(!photos.open(dir,j)) return 2;
    const QString document=QString::fromUtf8(R"({
        "version":1,"notes":[{"id":1,"content":"coffee ☕"}],"nextId":2,
        "events":[{"title":"Dinner","date":"2026-12-17"}],"format":"24h","delayIndex":2,
        "bookmarks":[{"url":"https://example.org/","title":"Start","timestamp":12}],
        "browser":{"v":1,"active":1,"tabs":[
            {"id":2,"title":"","history":[],"index":-1,"scroll":0},
            {"id":3,"title":"Help","history":["https://example.org/","https://example.org/help"],"index":1,"scroll":127}],
            "history":[{"title":"Help","url":"https://example.org/help","timestamp":21}],
            "shortcuts":[{"title":"Start","url":"https://example.org/"}]}
    })");
    if(phase=="write") {
        if(!store.set("state",document)) return 3;
        if(store.set("state",QStringLiteral("{\"x\":\"")+QString(131072,'a')+"\"}")) return 4;
        for (const char *record : {
            R"({"version":1,"wifiPassword":"sample"})",
            R"({"notes":[{"id":1,"content":"hello","token":"sample"}]})",
            R"({"alarms":[{"repeat":[{"secret":"sample"}]}]})",
            R"({"bookmarks":[{"url":"https://user@example.org/"}]})",
            R"({"bookmarks":[{"url":"https://example.org/?code=sample"}]})",
            R"({"bookmarks":[{"url":"https://example.org/#access_token=sample"}]})"}) {
            if (store.set("state",QString::fromUtf8(record)) || store.getString("state")!=document) return 17;
        }
        if (!PublicState::bookmark("https://example.org/help")) return 18;
        for (const auto &entry : {
            QString(document).replace("\"active\":1", "\"active\":2"),
            QString(document).replace("\"id\":3", "\"id\":2"),
            QString(document).replace("\"id\":3", "\"id\":3,\"privateMode\":true"),
            QString(document).replace("\"index\":1", "\"index\":8"),
            QString(document).replace("\"scroll\":127", "\"scroll\":-1"),
            QString(document).replace("\"scroll\":127", "\"draft\":\"unfinished\""),
            QString(document).replace("example.org/help","example.org/oauth/callback"),
            QString(document).replace("example.org/help","example.org/help?key=sample"),
            QString(document).replace("example.org/help","user@example.org/help"),
            QString(document).replace("\"timestamp\":21","\"private\":true"),
            QString(document).replace("\"shortcuts\":[", "\"shortcuts\":[{},")}) {
            if (store.set("state",entry) || store.getString("state")!=document) return 19;
        }
        QImage frame(480,360,QImage::Format_RGBA8888);
        for(int i=1;i<=4;i++) {
            frame.fill(QColor(i,86,210));
            if(photos.add(frame,i==4)!=i) return 5;
        }
        return photos.add(frame)?6:0;
    }
    if(store.getString("state")!=document) return 7;
    const auto list=photos.index();
    if(phase=="read") {
        if(list.size()!=4 || list.first().toMap()["album"]!="Screenshots") return 8;
        for(int i=1;i<=4;i++) {
            auto frame=photos.requestImage(QString::number(i),nullptr,{});
            if(frame.size()!=QSize(480,360) || frame.pixelColor(12,40)!=QColor(i,86,210)) return 9;
            if(!photos.erase(i)) return 10;
        }
        return 0;
    }
    return list.isEmpty() && photos.requestImage("1",nullptr,{}).isNull()?0:11;
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
#ifdef Q_OS_QNX
    if(argc==2) return check("/dev/shmem",argv[1]);
#endif
    if(argc==4) {
        QFile disk(argv[3]);
        if(!disk.open(QIODevice::ReadWrite|QIODevice::ExistingOnly) || disk.size()!=Journal::sectors*512) return 20;
#ifdef R1_MODEL_MMIO
        auto mapping=disk.map(0,disk.size());
        void *dev=mapping?r1_test_open(mapping,disk.size()):nullptr;
        if(!dev) return 27;
        Journal journal(dev,[](void *ctx,quint32 lba,void *data) {
            return r1_test_read(ctx,lba,data)!=0;
        },[](void *ctx,quint32 lba,const void *data) {
            return r1_test_write(ctx,lba,data)!=0;
        });
#else
        Journal journal(&disk,[](void *ctx,quint32 lba,void *data) {
            auto f=static_cast<QFile*>(ctx);
            return f->seek(lba*512) && f->read(static_cast<char*>(data),512)==512;
        },[](void *ctx,quint32 lba,const void *data) {
            auto f=static_cast<QFile*>(ctx);
            return f->seek(lba*512) && f->write(static_cast<const char*>(data),512)==512 && f->flush();
        });
#endif
        if(!journal.mount()) return 21;
#ifdef Q_OS_QNX
        if(QString(argv[1])!="/dev/shmem") return 25;
        for(const auto name:{"marathon.shell","marathon.roll"}) {
            const auto file=QString("/dev/shmem/")+name;
            for(const auto suffix:{"",".crc"})
                if(QFile::exists(file+suffix) && !QFile::remove(file+suffix)) return 26;
        }
#endif
        return check(argv[1],argv[2],&journal);
    }
    if(argc==3 && QString(argv[1])=="--empty-image") {
        QFile out(argv[2]);
        return out.open(QIODevice::WriteOnly|QIODevice::NewOnly) &&
               out.write(Journal::image())==512*Journal::sectors && out.flush()?0:22;
    }
#ifdef Q_OS_QNX
    return 12;
#else
    if(argc==3) return check(argv[1],argv[2]);
    QTemporaryDir dir;
    if(!dir.isValid()) return 13;
    const QString disk=dir.filePath("private.img");
    if(QProcess::execute(app.applicationFilePath(),{"--empty-image",disk})) return 23;
    for(const auto phase:{"write","read","deleted"}) {
        QTemporaryDir fresh;
        if(!fresh.isValid() || QProcess::execute(app.applicationFilePath(),{fresh.path(),phase,disk})) return 24;
        printf("PASS empty RAM, MMKV through MSDC0 image restore %s\n",phase);
    }
    for(const auto phase:{"write","read","deleted","corrupt"}) {
        if(QString(phase)=="corrupt") {
            QFile f(dir.filePath("marathon.shell.crc"));
            if(!f.open(QIODevice::WriteOnly|QIODevice::Truncate) || f.write("bad")!=3) return 14;
        }
        int rc=QProcess::execute(app.applicationFilePath(),{dir.path(),phase});
        if(rc) {fprintf(stderr,"%s failed %d\n",phase,rc);return 15;}
        printf("PASS fresh MMKV process %s\n",phase);
    }
    return 0;
#endif
}
