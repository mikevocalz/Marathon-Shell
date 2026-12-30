#include "conn-fixture.h"
#include "bt-socket.h"
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
static struct chip chip;
static struct soc1_conn conn;
static struct soc1_bt bt;
static struct bt_socket hub;
static struct btif_port port = {&chip, chip_status, chip_take, chip_give, chip_now};
static const uint8_t mine[6] = {0x02,0x11,0x22,0x33,0x44,0x55};

static int client(const char *path) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    strcpy(a.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    assert(fd >= 0 && !connect(fd, (struct sockaddr *)&a, sizeof a) && !fcntl(fd, F_SETFL, O_NONBLOCK));
    return fd;
}
static void turn(unsigned n) {
    while (n--) {
        int rc = bt_socket_step(&hub);
        assert(rc >= 0);
        if (!rc) chip_wait(&chip, 1000);
    }
}
static size_t gather(int fd, uint8_t *p, size_t n) {
    size_t have = 0;
    for (unsigned i = 0; i < 20000 && have < n; i++) {
        turn(1);
        ssize_t got = recv(fd, p + have, n - have, 0);
        if (got > 0) have += (size_t)got;
    }
    return have;
}
static void burst(struct chip *c, const uint8_t *p, unsigned n) {
    (void)p; (void)n;
    uint8_t e[258] = {H4_EVENT, 0xff, 255};
    for (unsigned i = 0; i < 5; i++) chip_send(c, STP_BT, e, sizeof e);
}
int main(void) {
    signal(SIGPIPE, SIG_IGN);
    struct h4_stream s = {0};
    size_t whole;
    const uint8_t event[] = {4,0x0e,4,1,3,0x0c,0}, empty[] = {1,3,0x0c,0};
    for (unsigned i = 0; i < sizeof event; i++) {
        assert(h4_take(&s, 1u << 4, event + i, 1, &whole) == 1);
        assert(whole == (i == sizeof event - 1 ? sizeof event : 0));
    }
    assert(h4_take(&s, 1u << 1, empty, 4, &whole) == 4 && whole == 4);
    assert(h4_take(&s, 1u << 1, event, 7, &whole) < 0 && h4_take(&s, ~0u, (uint8_t[]){9}, 1, &whole) < 0);
    assert(h4_take(&s, ~0u, (uint8_t[]){2,0,0,255,255}, 5, &whole) < 0);
    assert(soc1_bt_address_valid(mine) && !soc1_bt_address_valid((uint8_t[6]){0}));
    assert(!soc1_bt_address_valid((uint8_t[]){0,0,0x46,0x76,0x63,1}) &&
           !soc1_bt_address_valid((uint8_t[]){255,255,255,255,255,255}));
    puts("PASS H4 packets in any split, and rejected types, sizes and placeholder addresses");

    assert(!soc1_conn_start(&conn, &port, chip_wait, &chip, 60000000));
    assert(soc1_bt_open(&bt, &conn, (uint8_t[6]){1}, 60000000) < 0 && !chip.bt_on);
    assert(!soc1_bt_open(&bt, &conn, mine, 60000000) && chip.bt_on);
    assert(!memcmp(bt.address, mine, 6) && chip.address[0] == 0x55 && chip.address[5] == 0x02);
    assert(soc1_bt_send(&bt, event, sizeof event) < 0 && soc1_bt_send(&bt, empty, 5) < 0);

    char dir[] = "/tmp/r1-hci.XXXXXX", path[64];
    assert(mkdtemp(dir));
    snprintf(path, sizeof path, "%s/hci", dir);
    FILE *f = fopen(path, "w");
    assert(f && !fclose(f) && bt_socket_open(&hub, &bt, path) < 0 && !unlink(path));
    assert(!bt_socket_open(&hub, &bt, path));
    struct stat st;
    assert(!stat(path, &st) && (st.st_mode & 0777) == 0600);

    int fd = client(path);
    uint8_t in[8192];
    turn(5);
    int second = client(path);
    turn(5);
    assert(recv(second, in, 1, 0) == 0 && !close(second));
    /* Read address, sent one byte at a time and then forty in one write. */
    const uint8_t ask[] = {1,9,0x10,0};
    for (unsigned i = 0; i < 4; i++) { assert(send(fd, ask + i, 1, 0) == 1); turn(3); }
    assert(gather(fd, in, 13) == 13 && in[1] == 0x0e && in[7] == 0x55 && in[12] == 0x02);
    uint8_t many[160];
    for (unsigned i = 0; i < 40; i++) memcpy(many + 4 * i, ask, 4);
    assert(send(fd, many, sizeof many, 0) == sizeof many && gather(fd, in, 520) == 520);
    for (unsigned i = 0; i < 40; i++) assert(in[13 * i] == 4 && in[13 * i + 12] == 0x02);
    puts("PASS private socket, single client, split commands and forty queued commands");

    /* The controller comes back reset, with its address, for the next client. */
    assert(!close(fd));
    turn(20);
    assert(hub.client < 0 && !memcmp(bt.address, mine, 6));
    fd = client(path);
    assert(send(fd, ask, 4, 0) == 4 && gather(fd, in, 13) == 13 && in[12] == 0x02);
    assert(send(fd, "\x09", 1, 0) == 1);
    turn(20);
    assert(hub.client < 0 && !close(fd));
    /* A client that never reads is dropped, not fed a stream with a hole. */
    fd = client(path);
    chip.data = burst;
    const uint8_t acl[] = {2,1,0,1,0,0};
    for (unsigned i = 0; i < 4000 && (hub.client >= 0 || i < 5); i++) {
        if (send(fd, acl, sizeof acl, 0) < 0) break;
        turn(12);
    }
    turn(20);
    assert(hub.client < 0 && !memcmp(bt.address, mine, 6) && !close(fd));
    puts("PASS reset between clients, bad framing and a client that stops reading");

    bt_socket_close(&hub);
    assert(lstat(path, &st) < 0 && !rmdir(dir));
    assert(!soc1_bt_close(&bt, chip.us + 5000000) && !chip.bt_on);
    assert(!soc1_bt_open(&bt, &conn, NULL, chip.us + 5000000) && !soc1_bt_address_valid(bt.address));
    puts("PASS Bluetooth off, on again, and the ROM address when none is supplied");

    /* A dead link skips the off command. The close must still detach, or the
     * next packet reaches a Bluetooth object its owner has freed. */
    conn.link.error = STP_PORT_LOST;
    assert(soc1_bt_close(&bt, chip.us + 5000000) < 0);
    assert(!conn.bluetooth && !conn.bluetooth_context);
    conn.link.error = STP_OK;
    puts("PASS a close on a dead link detaches the packet callback and its context");
}
