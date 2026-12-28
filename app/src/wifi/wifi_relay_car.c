/* nbt-wifi and nbt-carplay on iDrive 4: sockets on 127.0.0.1, through the car's own network stack (wifi_relay.h).
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "wifi_relay.h"

void loop_tune(int s)
{
    const int one = 1;
    fcntl(s, F_SETFD, FD_CLOEXEC);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

static int loop_socket(struct sockaddr_in* a, unsigned port)
{
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    memset(a, 0, sizeof(*a));
#ifdef __QNX__
    a->sin_len = sizeof(*a);
#endif
    a->sin_family = AF_INET;
    a->sin_port = htons((unsigned short)port);
    a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s >= 0)
        loop_tune(s);
    return s;
}

int loop_listen(unsigned port)
{
    struct sockaddr_in a;
    const int one = 1, s = loop_socket(&a, port);
    if (s < 0)
        return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(s, (struct sockaddr*)&a, sizeof(a)) < 0 || listen(s, 2) < 0) {
        const int e = errno;
        close(s);
        errno = e;
        return -1;
    }
    return s;
}

int loop_connect(unsigned port)
{
    struct sockaddr_in a;
    const int s = loop_socket(&a, port);
    if (s < 0)
        return -1;
    if (connect(s, (struct sockaddr*)&a, sizeof(a)) < 0) {
        close(s);
        return -1;
    }
    return s;
}

int car_connect(unsigned port)
{
    struct timeval t = {0, 500000};
    const int s = loop_connect(port);
    if (s >= 0)
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    return s;
}

int car_read(int s, unsigned char* b, unsigned n)
{
    const ssize_t r = recv(s, b, n, 0);
    if (r >= 0)
        return (int)r;
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? -2 : -1;
}

int car_write(int s, const unsigned char* b, unsigned n)
{
    while (n) {
        const ssize_t r = send(s, b, n, 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return -1;
        b += r;
        n -= (unsigned)r;
    }
    return 0;
}

void car_end(int s)
{
    shutdown(s, SHUT_RDWR);
}

void car_close(int s)
{
    close(s);
}
