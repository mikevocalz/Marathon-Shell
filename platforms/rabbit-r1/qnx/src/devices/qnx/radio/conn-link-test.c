#include "conn-fixture.h"
static struct chip chip;
static struct soc1_conn conn;
static struct btif_port port = {&chip, chip_status, chip_take, chip_give, chip_now};
static unsigned echoed, echo_next;

static void echo(struct chip *c, const uint8_t *p, unsigned n) { chip_send(c, STP_BT, p, n); }
static void heard(void *ctx, const uint8_t *p, size_t n) {
    assert(ctx == &echoed && n == 5u + (echo_next * 37 % 1000));
    assert(p[5 - 1] == (n - 5) >> 8);
    for (size_t i = 5; i < n; i++) assert(p[i] == (uint8_t)(echo_next + i));
    echo_next++;
    echoed++;
}
static int start(enum chip_fault fault, uint64_t end) {
    memset(&chip, 0, sizeof chip);
    chip.fault = fault;
    return soc1_conn_start(&conn, &port, chip_wait, &chip, end);
}
static void bytes(void) {
    /* Frames worked out by hand from the vendor format. */
    static uint32_t regs[1024];
    regs[0x4c / 4] = 7;
    regs[0x48 / 4] = 1;
    assert(!btif_prepare(regs));
    assert(regs[0x6c / 4] == 1 && regs[0x60 / 4] == 0x18 && regs[0x4c / 4] == 4 && !regs[0x48 / 4]);
    regs[0x6c / 4] = UINT32_MAX;
    assert(btif_prepare(regs) < 0 && btif_prepare(NULL) < 0);
    assert(chip_crc((const uint8_t *)"123456789", 9) == 0xbb3d);
}
int main(void) {
    bytes();
    assert(!start(CHIP_GOOD, 60000000));
    assert(conn.ready && !conn.step && chip.calibrations == 1 && chip.full);
    printf("PASS STP switch, chip identity and one RF calibration\n");

    static const struct { enum chip_fault fault; const char *step; enum stp_error error; } bad[] = {
        {CHIP_MUTE, "query STP", STP_OK}, {CHIP_BAD_STATUS, "set chip", STP_OK},
        {CHIP_NO_CALIBRATION, "calibrate", STP_OK}, {CHIP_ASSERTS, "calibrate", STP_FIRMWARE_FAULT}};
    for (unsigned i = 0; i < 4; i++) {
        assert(start(bad[i].fault, 60000000) < 0 && !conn.ready);
        assert(!strcmp(conn.step, bad[i].step) && conn.link.error == bad[i].error);
        assert(soc1_conn_bluetooth(&conn, 1, 60000000) < 0);
    }
    assert(!strcmp(conn.link.fault, "assert@rf.c 7 "));
    assert(start(CHIP_GOOD, 200) < 0);
    printf("PASS silent, refusing, uncalibrated and asserting controllers, each named by step\n");

    /* Both directions at once, with loss and damage on each. */
    static const unsigned loss[][3] = {{0,0,0},{7,0,0},{0,4001,0},{0,0,5},{11,9973,13}};
    for (unsigned mode = 0; mode < 5; mode++) {
        assert(!start(CHIP_GOOD, 60000000) && !soc1_conn_bluetooth(&conn, 1, 60000000));
        chip.data = echo;
        chip.drop_every = loss[mode][0];
        chip.corrupt_every = loss[mode][1];
        chip.lose_every = loss[mode][2];
        conn.bluetooth = heard;
        conn.bluetooth_context = &echoed;
        echoed = echo_next = 0;
        for (unsigned i = 0; echoed < 500;) {
            uint8_t p[1100];
            unsigned n = i * 37 % 1000;
            if (i < 500) {
                p[0] = H4_ACL; p[1] = 1; p[2] = 0; p[3] = (uint8_t)n; p[4] = (uint8_t)(n >> 8);
                for (unsigned j = 5; j < n + 5; j++) p[j] = (uint8_t)(i + j);
                int rc = i - echoed < 6 ? stp_link_send(&conn.link, STP_BT, p, n + 5) : 1;
                assert(rc >= 0);
                if (!rc) i++;
            }
            int moved = stp_link_poll(&conn.link);
            assert(moved >= 0 && chip.us < 600000000);
            if (!moved) chip_wait(&chip, 1000);
        }
        assert(echoed == 500);
        if (mode) assert(conn.link.count.resent || conn.link.count.repeated);
        else assert(!conn.link.count.resent && !conn.link.count.rejected);
    }
    printf("PASS 500 packets each way in order, then with dropped, damaged and unanswered frames\n");

    assert(!start(CHIP_GOOD, 60000000));
    chip.fault = CHIP_MUTE;
    uint8_t one[2048] = {1};
    for (unsigned i = 0; i < 7; i++) assert(!stp_link_send(&conn.link, STP_BT, one, sizeof one));
    assert(stp_link_send(&conn.link, STP_BT, one, 1) == 1);
    assert(stp_link_send(&conn.link, STP_BT, one, 2049) < 0 && stp_link_send(&conn.link, 8, one, 1) < 0);
    uint64_t began = chip.us;
    while (stp_link_poll(&conn.link) >= 0) chip_wait(&chip, 1000);
    assert(conn.link.error == STP_PEER_SILENT && conn.link.retries == 11);
    assert(chip.us - began > 11u * STP_RETRY_US && stp_link_send(&conn.link, STP_BT, one, 1) < 0);
    printf("PASS full window, size limits and a peer that stops answering\n");
}
