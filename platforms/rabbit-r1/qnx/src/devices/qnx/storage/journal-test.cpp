#include "journal.h"
#include <cstdio>
#include <cstdlib>
#define REQUIRE(x) do { if(!(x)) {fprintf(stderr,"failed line %d\n",__LINE__);abort();} } while(0)
struct Disk {
    QByteArray image=Journal::image();
    int fail=-1;
    static bool read(void *p,quint32 lba,void *v) {
        auto &d=*static_cast<Disk*>(p);
        REQUIRE(lba<Journal::sectors);
        memcpy(v,d.image.constData()+512*lba,512);
        return true;
    }
    static bool write(void *p,quint32 lba,const void *v) {
        auto &d=*static_cast<Disk*>(p);
        REQUIRE(lba>=Journal::stride && lba<Journal::sectors);
        bool ok=d.fail--!=0;
        memcpy(d.image.data()+512*lba,v,ok?512:128);
        return ok;
    }
    Journal open(){return Journal(this,read,write);}
};
int main() {
    Disk d;
    auto j=d.open();
    REQUIRE(!j.save(0,"before mount") && j.mount());
    REQUIRE(!j.save(-1,{}) && !j.save(5,{}) && !j.save(0,QByteArray(131073,'x')));
    REQUIRE(j.save(0,"first") && j.save(0,"second"));
    QByteArray next(2191,'a');
    for(int i=0;i<6;i++){
        Disk copy=d;copy.fail=i;
        auto writer=copy.open();
        REQUIRE(writer.mount() && !writer.save(0,next) && !writer.save(0,next));
        auto restart=copy.open();
        REQUIRE(restart.mount() && restart.restored[0]=="second");
    }
    REQUIRE(j.save(0,next));
    d.image[512*(Journal::stride+1)]='b';
    auto recover=d.open();
    REQUIRE(recover.mount() && recover.restored[0]=="second");
    d.image[512]='!';
    REQUIRE(!j.mount() && !j.save(0,"bad"));
    puts("PASS torn sectors, CRC recovery, range limits and volume identity");
}
