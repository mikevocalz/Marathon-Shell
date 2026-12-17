#include "MMKV.h"
#include <cstdio>
int main(int argc,char **argv) {
    if(argc!=3) return 2;
    MMKV::initializeMMKV(argv[1],MMKVLogError);
    auto *db=MMKV::mmkvWithID("marathon.check");
    if(!db) return 3;
    if(argv[2][0]=='w') {
        if(!db->set(std::string("R1 storage"),"probe")) return 4;
        db->sync();
    }
    std::string result;
    bool ok=db->getString("probe",result) && result=="R1 storage";
    db->close();
    if(ok) puts("MMKV probe passed");
    return ok?0:5;
}
