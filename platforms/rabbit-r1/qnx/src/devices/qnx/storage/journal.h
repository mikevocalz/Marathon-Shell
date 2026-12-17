#pragma once
#include <QByteArray>
#include <QtEndian>
#include <zlib.h>
#include <cstring>

// Relative sectors only. A successful sector write must be durable on return.
class Journal {
public:
    using Read=bool (*)(void *,quint32,void *);
    using Write=bool (*)(void *,quint32,const void *);
    static constexpr quint32 stride=4096, sectors=11*stride;
private:
    void *ctx;
    Read read;
    Write write;
    quint64 generation[5]{};
    bool mounted=false;
    static quint32 crc(const QByteArray &a) {
        return crc32(0,reinterpret_cast<const Bytef*>(a.constData()),a.size());
    }
    static int limit(int key) {return key ? 480*640*4+24 : 128*1024;}
    static QByteArray header(int key,quint64 seq,const QByteArray &data) {
        QByteArray h(512,0);
        memcpy(h.data(),"MR1MV001",8);
        qToLittleEndian<quint32>(key,h.data()+8);
        qToLittleEndian<quint64>(seq,h.data()+12);
        qToLittleEndian<quint32>(data.size(),h.data()+20);
        qToLittleEndian<quint32>(crc(data),h.data()+24);
        qToLittleEndian<quint32>(crc(h.left(508)),h.data()+508);
        return h;
    }
    static quint32 base(int key,int bank) {return (1+2*key+bank)*stride;}
    enum Result {Good,Invalid,Io};
    Result load(int key,int bank,quint64 &seq,QByteArray &value) {
        const auto start=base(key,bank);
        QByteArray h(512,0);
        if(!read(ctx,start,h.data())) return Io;
        seq=qFromLittleEndian<quint64>(h.constData()+12);
        auto size=qFromLittleEndian<quint32>(h.constData()+20);
        if(!seq || (seq&1)!=quint64(bank) || size>quint32(limit(key)) ||
           crc(h.left(508))!=qFromLittleEndian<quint32>(h.constData()+508)) return Invalid;
        value.resize((size+511)&~511u);
        for(int i=0;i<value.size();i+=512)
            if(!read(ctx,start+1+i/512,value.data()+i)) return Io;
        value.truncate(size);
        return h==header(key,seq,value)?Good:Invalid;
    }
public:
    Journal(void *c,Read r,Write w):ctx(c),read(r),write(w){}
    // Only used to produce an offline empty image. No device formatter.
    static QByteArray image() {
        QByteArray out(sectors*512,0);
        out.replace(0,512,header(5,1,{}));
        out.replace(512,512,header(5,1,{}));
        for(int i=0;i<5;i++) out.replace(base(i,1)*512,512,header(i,1,{}));
        return out;
    }
    QByteArray restored[5];
    bool healthy() const {return mounted;}
    void *observer=nullptr;
    void (*onFailure)(void *)=nullptr;
    bool failure() {
        mounted=false;
        if(onFailure) onFailure(observer);
        return false;
    }
    bool mount() {
        mounted=false;
        QByteArray h(512,0);
        for(int i=0;i<2;i++)
            if(!read(ctx,i,h.data()) || h!=header(5,1,{})) return false;
        for(int key=0;key<5;key++) {
            generation[key]=0;
            for(int bank=0;bank<2;bank++) {
                QByteArray v;
                quint64 seq=0;
                auto result=load(key,bank,seq,v);
                if(result==Io) return false;
                if(result==Good && seq>generation[key]) {
                    generation[key]=seq;
                    restored[key]=v;
                }
            }
            if(!generation[key]) return false;
        }
        return mounted=true;
    }
    bool save(int key,const QByteArray &v) {
        if(!mounted || key<0 || key>=5 || v.size()>limit(key) || !write) return false;
        auto seq=generation[key]+1;
        if(!seq) return false;
        const auto start=base(key,seq&1);
        mounted=false;
        for(int i=0;i<v.size();i+=512) {
            char sector[512]={};
            memcpy(sector,v.constData()+i,qMin<qsizetype>(512,v.size()-i));
            if(!write(ctx,start+1+i/512,sector)) return failure();
        }
        if(!write(ctx,start,header(key,seq,v).constData())) return failure();
        QByteArray verify;
        quint64 check=0;
        if(load(key,seq&1,check,verify)!=Good || check!=seq || verify!=v) return failure();
        generation[key]=seq;
        return mounted=true;
    }
};
