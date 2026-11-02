// Veda Hub's room bus, client side (net.h). Plain POSIX sockets: the PS5 title and the Mac test build share it.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fd = -1;
static uint8_t in[4 + NET_MAX + 8];
static size_t have;      // bytes in `in`
static size_t consumed;  // the frame handed out last time, dropped on the next call

int net_open(const char *addr) {
  char host[64];
  int port = 0;
  if (sscanf(addr, "%63[^:]:%d", host, &port) != 2 || port <= 0 || port > 65535) return -1;
  struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
  if (inet_pton(AF_INET, host, &a.sin_addr) != 1) return -1;
  net_close();
  if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) return -1;
  int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { net_close(); return -1; }
  return 0;
}

void net_close(void) {
  if (fd >= 0) close(fd);
  fd = -1;
  have = consumed = 0;
}

int net_up(void) { return fd >= 0; }

int net_send(int type, const void *data, size_t len) {
  if (fd < 0 || len > NET_MAX - 1) return -1;
  uint8_t head[5] = {(uint8_t)((len + 1) >> 24), (uint8_t)((len + 1) >> 16), (uint8_t)((len + 1) >> 8), (uint8_t)(len + 1), (uint8_t)type};
  for (const uint8_t *p = head, *end = head + 5;;) {  // header, then the data: blocking (small, and TCP buffers it)
    for (; p < end;) {
      ssize_t n = send(fd, p, (size_t)(end - p), 0);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) { net_close(); return -1; }
      p += n;
    }
    if (end != head + 5 || !len) break;
    p = data, end = (const uint8_t *)data + len;
  }
  return 0;
}

int net_recv(const uint8_t **data, size_t *len) {
  if (fd < 0) return -1;
  if (consumed) {
    memmove(in, in + consumed, have - consumed);
    have -= consumed;
    consumed = 0;
  }
  for (;;) {
    if (have >= 4) {
      size_t flen = (size_t)in[0] << 24 | (size_t)in[1] << 16 | (size_t)in[2] << 8 | in[3];
      if (flen < 1 || flen > NET_MAX) { net_close(); return -1; }  // not the hub's framing
      if (have >= 4 + flen) {
        *data = in + 5;
        *len = flen - 1;
        consumed = 4 + flen;
        return in[4];
      }
    }
    ssize_t n = recv(fd, in + have, sizeof in - have, MSG_DONTWAIT);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
    if (n <= 0) { net_close(); return -1; }
    have += (size_t)n;
  }
}
