#ifndef MARATHON_BT_SOCKET_H
#define MARATHON_BT_SOCKET_H
#include "bt-hci.h"

/* The controller as a private Unix stream socket carrying plain H4, which
 * host stacks accept in place of a UART. One client at a time, same user
 * only. The controller is reset whenever a client leaves. */
struct bt_socket {
    struct soc1_bt  *bt;
    int              listener, client;
    char             path[96];
    uint8_t          from[1024], to[65536];
    size_t           from_at, from_end, to_at, to_end;
    struct h4_stream out;
    size_t           ready;
    int              dropped;
};
int bt_socket_open(struct bt_socket *, struct soc1_bt *, const char *path);
/* 1 did work, 0 idle, -1 radio or socket failure. Never blocks, except to
 * reset the controller after a client has gone. */
int  bt_socket_step(struct bt_socket *);
void bt_socket_close(struct bt_socket *);
#endif
