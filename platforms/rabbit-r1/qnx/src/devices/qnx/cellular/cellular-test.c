#include "ccci-stream.h"
#include "lte-session.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t get(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i); }
static void header(uint8_t *p, uint32_t more, uint32_t n, uint32_t slot) {
    put(p, more); put(p + 4, n); put(p + 8, 14 | 7u << 16); put(p + 12, slot); put(p + 16, 0x1001);
}
static void framing(void) {
    static struct ccci_reader r;
    struct ccci_request q;
    uint8_t p[CCCI_FRAGMENT] = {0};
    /* Open "Z:" with flags, in two fragments. */
    uint8_t body[20] = {2,0,0,0, 4,0,0,0, 'Z',0,':',0, 4,0,0,0, 0,9,0,0};
    header(p, 1u << 31, 30, 1); memcpy(p + 20, body, 10);
    assert(ccci_read(&r, 14, p, 30, &q) == 0);
    header(p, 0, 30, 1); memcpy(p + 20, body + 10, 10);
    assert(ccci_read(&r, 14, p, 30, &q) == 1 && q.operation == 0x1001 && q.slot == 1 && q.count == 2);
    assert(q.value[0].size == 4 && q.value[0].bytes[0] == 'Z' && get(q.value[1].bytes) == 0x900);
    header(p, 0, 40, 5); assert(ccci_read(&r, 14, p, 40, &q) < 0);
    header(p, 0, 41, 1); assert(ccci_read(&r, 14, p, 40, &q) < 0);
    header(p, 0, 40, 1); assert(ccci_read(&r, 32, p, 40, &q) < 0);
    put(body + 4, 0xfffffff0); memcpy(p + 20, body, 20);
    assert(ccci_read(&r, 14, p, 40, &q) < 0);
    put(p + 20, 9); assert(ccci_read(&r, 14, p, 40, &q) < 0);
    header(p, 1u << 31, CCCI_FRAGMENT, 2);
    int rc = 0;
    for (unsigned i = 0; i < 19 && !rc; i++) rc = ccci_read(&r, 14, p, CCCI_FRAGMENT, &q);
    assert(rc < 0 && !r.have[2]);

    /* A read reply larger than two fragments goes back out byte for byte. */
    static uint8_t data[8001], back[9000];
    for (unsigned i = 0; i < sizeof data; i++) data[i] = (uint8_t)(i * 7);
    uint8_t zero[4] = {0}, size[4];
    put(size, sizeof data);
    q = (struct ccci_request){.channel = 14, .slot = 3, .operation = 0x1003};
    struct ccci_value v[] = {{zero, 4}, {size, 4}, {data, sizeof data}};
    size_t have = 0;
    unsigned parts = 0;
    for (int n; (n = ccci_reply(&q, v, 3, parts, p)) > 0; parts++) {
        assert(get(p + 4) == (uint32_t)n && get(p + 8) == 15 && get(p + 12) == 3 && get(p + 16) == 0xffff1003);
        assert(!!(get(p) >> 31) == (parts < 2));
        memcpy(back + have, p + 20, (size_t)n - 20);
        have += (size_t)n - 20;
    }
    assert(parts == 3 && get(back) == 3 && get(back + 20) == sizeof data && !memcmp(back + 24, data, sizeof data));
    assert(have == 24 + 8004 && ccci_reply(&q, v, 9, 0, p) < 0);
    puts("PASS modem requests across fragments, hostile lengths and a three-fragment file reply");
}

static char sent[256];
static int fail_write;
static int write_at(void *ctx, const char *p, size_t n) {
    assert(ctx == sent && n < sizeof sent && p[n - 1] == '\r');
    memcpy(sent, p, n - 1);
    sent[n - 1] = 0;
    return fail_write;
}
static struct lte_session s;
static uint64_t now;
static void say(const char *text) { /* One byte at a time: reads may split anywhere. */
    for (; *text; text++) lte_receive(&s, text, 1, now);
}
static void expect(const char *cmd, const char *reply) {
    sent[0] = 0;
    lte_tick(&s, ++now);
    if (strcmp(sent, cmd)) { printf("wanted %s, got %s in state %d\n", cmd, sent, s.state); abort(); }
    say(reply);
}
static void boot(const char *apn) {
    assert(!lte_open(&s, write_at, sent, now) && !lte_want(&s, 1, apn));
    lte_tick(&s, ++now);
    say("\r\n+EIND: 64\r\n");
    assert(lte_tick(&s, ++now) == LTE_WAITING);
    say("\r\n+EIND: 128\r\n");
    expect("ATE0Q0V1", "ATE0Q0V1\r\r\nOK\r\n");
    expect("AT+CMEE=1", "OK\r\n"); expect("AT+CGEREP=1,0", "OK\r\n"); expect("AT+CEREG=1", "OK\r\n");
    expect("AT+EGTYPE=1", "ERROR\r\n"); expect("AT+CFUN=4", "OK\r\n");
}
static void sim(void) {
    expect("AT+CPIN?", "+CME ERROR: 14\r\n");
    lte_tick(&s, now += 499); assert(!s.busy);
    expect("AT+CPIN?", "+CPIN: READY\r\n\r\nOK\r\n");
    expect("AT+EIFCONFIG=3", "OK\r\n"); expect("AT+EIAREG=1", "OK\r\n"); expect("AT+EDALLOW=1", "OK\r\n");
    lte_tick(&s, ++now);
    say("OK\r\n");
    assert(!strcmp(sent, "AT+CFUN=1") && s.state == LTE_SEARCHING);
}
static void online(void) {
    say("+CEREG: 2\r\n");
    assert(lte_tick(&s, ++now) == LTE_SEARCHING);
    say("+EIAREG: ME ATTACH \"fast.t-mobile.com.mnc260.mcc310.gprs\",3,0\r\n+CEREG: 1\r\n");
    lte_tick(&s, ++now);
}
int main(void) {
    framing();
    boot(NULL); sim(); online();
    expect("AT+EAPNACT=1,\"fast.t-mobile.com\",\"default\",0", "+CGEV: ME PDN ACT 1\r\n"
           "+EIF: 201, ifup, 3, 10.1.2.3, FE:80:00:00:00:00:00:00:00:00:00:00:00:00:00:01, 0\r\nOK\r\n");
    expect("AT+EIF=201,\"ifst\",\"up\",3", "OK\r\n");
    expect("AT+CGCONTRDP=1", "+CGCONTRDP: 0,5,\"ims\",\"\",\"\",\"9.9.9.9\"\r\n+CGCONTRDP: 1,5,\"fast\","
           "\"10.1.2.3.255.0.0.0\",\"\",\"192.0.2.53\",\"0.0.0.0\",\"\",\"\",0,0,1440\r\n+CGCONTRDP: 1,5,\"fast\",\"\",\"\","
           "\"32.1.13.184.0.0.0.0.0.0.0.0.0.0.0.83\"\r\nOK\r\n");
    assert(lte_tick(&s, ++now) == LTE_ONLINE && s.link.interface == 1 && s.link.mtu == 1440);
    assert(!strcmp(s.link.ipv4, "10.1.2.3") && !strcmp(s.link.ipv6, "fe80:0:0:0:0:0:0:1"));
    assert(!strcmp(s.link.dns[0], "192.0.2.53") && !strcmp(s.link.dns[1], "2001:db8:0:0:0:0:0:53"));
    say("+CGEV: NW PDN DEACT 7\r\n");
    assert(lte_tick(&s, ++now) == LTE_ONLINE);
    lte_want(&s, 0, NULL);
    expect("AT+EIF=201,\"ifst\",\"down\",3", "+CME ERROR: 65535\r\n");
    expect("AT+CFUN=4", "OK\r\n");
    assert(lte_tick(&s, ++now) == LTE_IDLE && !s.link.ipv4[0]);
    puts("PASS SIM to online with both address families, network DNS and MTU, then off");

    /* A reused attach, then losses with a growing wait. */
    lte_want(&s, 1, "internet");
    for (unsigned i = 0, wait = 10000; i < 9; i++) {
        lte_tick(&s, ++now);
        assert(!strcmp(sent, "AT+CFUN=1"));
        say("OK\r\n+CEREG: 5\r\n");
        lte_tick(&s, ++now);
        expect("AT+EAPNACT=1,\"internet\",\"default\",0", i ? "+CME ERROR: 4355\r\n" : "+CGEV: ME PDN ACT 0\r\nOK\r\n");
        if (!i) {
            expect("AT+EPDN=0,\"ifst\",20", "+EPDN: 0, \"new\", 1, 100, 1500, 1, \"10.0.0.9\"\r\nOK\r\n");
            expect("AT+EIF=100,\"ifst\",\"up\",1", "OK\r\n"); expect("AT+CGCONTRDP=0", "OK\r\n");
            assert(s.state == LTE_ONLINE && s.link.interface == 0 && s.link.mtu == 1500);
            say("+CGEV: NW DETACH\r\n");
            expect("AT+EIF=100,\"ifst\",\"down\",1", "OK\r\n");
        }
        expect("AT+CFUN=4", "OK\r\n");
        assert(s.state == LTE_BACKOFF && s.until == now + wait);
        assert(lte_tick(&s, now += wait - 1) == LTE_BACKOFF);
        lte_tick(&s, ++now);
        wait = wait * 2 > 720000 ? 720000 : wait * 2;
    }
    puts("PASS reused attach, detach, refusals and a wait that grows from 10 s to 12 min");

    boot(NULL); expect("AT+CPIN?", "+CPIN: SIM PIN\r\nOK\r\n");
    sent[0] = 0;
    assert(lte_tick(&s, now += 60000) == LTE_LOCKED && !sent[0]);
    boot(NULL); expect("AT+CPIN?", "+CME ERROR: 10\r\n"); assert(s.state == LTE_NO_SIM);
    boot(NULL); sim();
    assert(lte_tick(&s, now += 75001) == LTE_LEAVING || s.state == LTE_LEAVING);
    assert(lte_want(&s, 1, "a\",\"b") < 0 && lte_want(&s, 1, "a\rAT") < 0);
    char noise[2000]; memset(noise, 'x', sizeof noise);
    lte_receive(&s, noise, sizeof noise, now); say("\r\n+EIF: 1\r\n+EPDN:\r\n+CGEV: \r\n+CGCONTRDP: ,,\r\n+CEREG:\r\n+EIAREG:\r\n");
    lte_open(&s, write_at, sent, now); fail_write = 1;
    lte_tick(&s, now += 10001); assert(lte_tick(&s, ++now) == LTE_FAILED);
    srand(1); fail_write = 0;
    for (unsigned i = 0; i < 200000; i++) {
        static const char *bits[] = {"\r\n","OK","+EIF: ","+EPDN: ","\"new\"",",","ifup","128","+EIND: ","+CGEV: ",
            "NW DETACH","+CGCONTRDP: ","1","10.0.0.1",":","+CEREG: ","5","ERROR","+CPIN: ","READY"," ","ME PDN ACT 1","+EIAREG: ME ATTACH \"x\""};
        if (i % 500 == 0) { lte_open(&s, write_at, sent, now); lte_want(&s, 1, NULL); }
        say(bits[(unsigned)rand() % (sizeof bits / sizeof *bits)]);
        lte_tick(&s, now += (unsigned)rand() % 300);
    }
    puts("PASS locked and absent SIM, no signal, APN injection, a dead channel and 200000 random fragments");
}
