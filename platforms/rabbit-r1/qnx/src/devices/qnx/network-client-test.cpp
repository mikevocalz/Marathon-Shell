#ifndef R1_NETWORK_CLIENT_TEST
#error Use a separate test endpoint
#endif
#include "network-client.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
static void check(bool ok) {
    if (!ok) { std::fprintf(stderr,"network client regression\n"); std::abort(); }
}
int main(){
    NetworkClient client;
    auto *e=scan_open(1);
    if(!e) return 1;
    std::atexit([]{shm_unlink(R1_SCAN_NODE);});
    check(!client.available());
    e->heartbeat=scan_time();
    check(client.available() && client.begin() && !client.begin());
    check(client.poll()["state"].toInt()==0);
    check(scan_claim(e,SCAN_REQUEST,SCAN_BUSY));
    e->result.count=4;
    auto *ap=e->result.ap;
    ap[0].channel=1;ap[0].rcpi=255;
    ap[1].channel=149;ap[1].rcpi=110;ap[1].privacy=1;
    std::memcpy(ap[1].ssid,"<b>Lab</b>",10);ap[1].length=10;
    ap[2].channel=6;ap[2].rcpi=94;
    std::memcpy(ap[2].ssid,"a\0b",3);ap[2].length=3;
    ap[3].channel=11;ap[3].rcpi=90;
    std::memcpy(ap[3].ssid,"\xe2\x80\xae",3);ap[3].length=3;
    check(scan_claim(e,SCAN_BUSY,SCAN_RESULTS));
    auto result=client.poll();
    auto rows=result["rows"].toList();
    check(result["state"].toInt()==1 && rows.size()==4 && !e->result.count);
    check(rows[0].toMap()["name"]=="<b>Lab</b>" && rows[0].toMap()["detail"]=="5 GHz   Secured   -55 dBm");
    check(rows[1].toMap()["name"]=="SSID  610062");
    check(rows[2].toMap()["name"]=="SSID  e280ae");
    check(rows[3].toMap()["name"]=="Hidden network");
    check(client.begin() && scan_claim(e,SCAN_REQUEST,SCAN_BUSY));
    client.close();
    check(scan_claim(e,SCAN_CANCEL,SCAN_IDLE));
    check(client.begin() && scan_claim(e,SCAN_REQUEST,SCAN_BUSY));
    e->result.count=33;
    check(scan_claim(e,SCAN_BUSY,SCAN_RESULTS));
    check(client.poll()["state"].toInt()<0 && !e->result.count);
    e->heartbeat=0;
    check(!client.begin());
    munmap(e,sizeof(*e));
    std::puts("PASS network client, signal sorting, escaped binary and directional names, hidden SSID, cancellation and malformed count");
}
