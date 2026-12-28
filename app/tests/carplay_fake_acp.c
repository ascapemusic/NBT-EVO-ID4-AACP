/* PC tests: stands in for cp_acp.c (the car's Apple chip): a fixed "certificate", the challenge padded as "signature".
 * SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
#include "cp.h"
int acp_open(void) { return 0; }
int acp_major(void) { return 2; }
int acp_cert(const unsigned char** cert, unsigned* n)
{
    *cert = (const unsigned char*)"test certificate";
    *n = 16;
    return 0;
}
int acp_sign(const unsigned char* challenge, unsigned clen, unsigned char* sig, unsigned* slen)
{
    memset(sig, 0xa5, 128);
    memcpy(sig, challenge, clen);
    *slen = 128;
    return 0;
}
