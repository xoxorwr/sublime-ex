// Small messages between programs on this computer.
#pragma once
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct { int tick, health; } snapshot;

static inline struct sockaddr_in net_at(int port) {
    return (struct sockaddr_in){ .sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
}

static inline int net_open(int port) { // 0: any port
    struct sockaddr_in at = net_at(port);
    int on = 1, fd = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    return bind(fd, (struct sockaddr *)&at, sizeof at) ? -1 : fd;
}

static inline void net_send(int fd, int port, const void *data, int size) {
    struct sockaddr_in to = net_at(port);
    sendto(fd, data, size, 0, (struct sockaddr *)&to, sizeof to);
}

static inline int net_read(int fd, void *data, int size) { // returns the port it came from, or 0
    struct sockaddr_in from;
    socklen_t len = sizeof from;
    return recvfrom(fd, data, size, 0, (struct sockaddr *)&from, &len) == size ? ntohs(from.sin_port) : 0;
}
