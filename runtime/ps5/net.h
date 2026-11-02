// Veda Hub's room bus (veda-hub docs/netplay.md): TCP to the hub on this machine, frames of
// u32 length (big endian, type included) · u8 type · data. Type 1 = CTRL (JSON), 2 = DATA (u8 player + bytes).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

#define NET_CTRL 1
#define NET_DATA 2
#define NET_MAX (64 * 1024)  // the most a frame carries

int net_open(const char *addr);  // "ip:port"; 0 = connected
void net_close(void);
int net_up(void);
int net_send(int type, const void *data, size_t len);  // DATA: data starts with the player byte (the hub fills it in)
// The next whole frame if one has arrived, without waiting: its type, *data (valid until the next call) and *len.
// 0 = none yet, -1 = the connection is gone.
int net_recv(const uint8_t **data, size_t *len);
