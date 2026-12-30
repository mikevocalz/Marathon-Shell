#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "bt-socket.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static int private_fd(int fd) {
#ifdef SO_NOSIGPIPE
    int on = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on)) return -1;
#endif
    int flags = fcntl(fd, F_GETFL);
    return flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0 ||
           fcntl(fd, F_SETFD, FD_CLOEXEC) < 0;
}
static int same_user(int fd) {
#ifdef __linux__
    struct ucred peer;
    socklen_t n = sizeof peer;
    return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &n) && peer.uid == geteuid();
#else
    uid_t uid;
    gid_t gid;
    return !getpeereid(fd, &uid, &gid) && uid == geteuid();
#endif
}

static void toward_client(void *ctx, const uint8_t *p, size_t n) {
    struct bt_socket *s = ctx;
    if (s->client < 0 || s->dropped) return;
    if (s->to_at && sizeof s->to - s->to_end < n) {
        memmove(s->to, s->to + s->to_at, s->to_end - s->to_at);
        s->to_end -= s->to_at;
        s->to_at = 0;
    }
    /* A missing event would leave the host stack wrong for good, so a
     * client that stops reading is disconnected instead. */
    if (sizeof s->to - s->to_end < n) { s->dropped = 1; return; }
    memcpy(s->to + s->to_end, p, n);
    s->to_end += n;
}

int bt_socket_open(struct bt_socket *s, struct soc1_bt *bt, const char *path) {
    struct sockaddr_un name = {.sun_family = AF_UNIX};
    if (!s || !bt || !bt->on || bt->packet || !path || path[0] != '/' ||
        strlen(path) >= sizeof s->path) return -1;
    memset(s, 0, sizeof *s);
    s->client = -1;
    strcpy(s->path, path);
    strcpy(name.sun_path, path);
    /* Clear only a socket left by an earlier run of this user. */
    struct stat st;
    if (!lstat(path, &st) &&
        (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || unlink(path))) return -1;
    s->listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s->listener < 0) return -1;
    mode_t mask = umask(0177);
    int bound = bind(s->listener, (struct sockaddr *)&name, sizeof name);
    umask(mask);
    if (bound || private_fd(s->listener) || listen(s->listener, 1)) {
        close(s->listener);
        if (!bound) unlink(path);
        return -1;
    }
    s->bt = bt;
    bt->context = s;
    bt->packet = toward_client;
    return 0;
}

static int hang_up(struct bt_socket *s) {
    struct btif_port *port = s->bt->conn->link.port;
    close(s->client);
    s->client = -1;
    s->from_at = s->from_end = s->to_at = s->to_end = s->ready = s->out.have = 0;
    s->dropped = 0;
    return soc1_bt_reset(s->bt, port->now(port->base) + 4000000) ? -1 : 1;
}

/* Move whole packets to the radio. Stops, keeping its place, while the STP
 * window is full. Socket buffering then holds the client back. */
static int from_client(struct bt_socket *s) {
    int moved = 0;
    for (;;) {
        if (s->ready) {
            int rc = soc1_bt_send(s->bt, s->out.packet, s->ready);
            if (rc) return rc < 0 ? -1 : moved;
            s->ready = 0;
            moved = 1;
        }
        if (s->from_at == s->from_end) {
            ssize_t n = recv(s->client, s->from, sizeof s->from, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return moved;
            if (n <= 0) return -1;
            s->from_at = 0;
            s->from_end = (size_t)n;
        }
        int used = h4_take(&s->out, 1u << H4_COMMAND | 1u << H4_ACL | 1u << H4_SCO,
                           s->from + s->from_at, s->from_end - s->from_at, &s->ready);
        if (used < 0) return -1;
        s->from_at += (size_t)used;
    }
}

int bt_socket_step(struct bt_socket *s) {
    if (!s || !s->bt) return -1;
    int moved = stp_link_poll(&s->bt->conn->link);
    if (moved < 0) return -1;
    int fd = accept(s->listener, NULL, NULL);
    if (fd >= 0) {
        if (s->client >= 0 || !same_user(fd) || private_fd(fd)) close(fd);
        else s->client = fd;
        moved = 1;
    } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR && errno != ECONNABORTED)
        return -1;
    if (s->client < 0) return moved;
    int rc = from_client(s);
    if (rc < 0 || s->dropped) return hang_up(s);
    moved |= rc;
    while (s->to_at < s->to_end) {
        ssize_t n = send(s->client, s->to + s->to_at, s->to_end - s->to_at, MSG_NOSIGNAL);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
        if (n <= 0) return hang_up(s);
        s->to_at += (size_t)n;
        moved = 1;
    }
    if (s->to_at == s->to_end) s->to_at = s->to_end = 0;
    return moved;
}

void bt_socket_close(struct bt_socket *s) {
    if (!s || !s->bt) return;
    s->bt->packet = NULL;
    if (s->client >= 0) close(s->client);
    close(s->listener);
    unlink(s->path);
    s->bt = NULL;
}
