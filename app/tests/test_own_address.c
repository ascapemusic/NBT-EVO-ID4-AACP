/* SPDX-License-Identifier: GPL-3.0-only
 * Host test of src/carplay/own_address.h: CarPlay's second address on the hotspot, and the next one when the car refuses it. */
#include "../src/carplay/own_address.h"
#include <assert.h>
#include <string.h>

static char tried[200];
static int set(void* refused, const char* ip)
{
    strcat(tried, strrchr(ip, '.') + 1);
    return strstr((const char*)refused, strrchr(ip, '.')) ? -1 : 0;
}

int main(void)
{
    char ip[24];
    assert(!own_address("192.168.10.1", ip, sizeof(ip), set, "") && !strcmp(ip, "192.168.10.2") && !strcmp(tried, "2"));
    tried[0] = 0;
    assert(!own_address("192.168.10.1", ip, sizeof(ip), set, ".2") && !strcmp(ip, "192.168.10.3") && !strcmp(tried, "23"));
    tried[0] = 0;   /* never the car's own */
    assert(!own_address("192.168.10.2", ip, sizeof(ip), set, "") && !strcmp(ip, "192.168.10.3") && !strcmp(tried, "3"));
    tried[0] = 0;
    assert(own_address("192.168.10.1", ip, sizeof(ip), set, ".2.3.4.5.6.7.8.9") && !ip[0] && !strcmp(tried, "23456789"));
    tried[0] = 0;
    assert(own_address("", ip, sizeof(ip), set, "") && !tried[0]);
    puts("test_own_address OK");
    return 0;
}
