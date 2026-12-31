#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu (patch_x509_empty_name); JayJay3071 and the NBT Android Auto contributors
"""Makes the folder CPDEPS for build-carplay.sh from the official sources of five libraries.

    prepare_carplay_deps.py MBEDTLS-3.6.7 MONOCYPHER-4.0.2 LWIP-2.2.1 OPUS-1.5.2 FAAD2-2.11.2 OUTPUT-FOLDER     (all folders)

Mbed TLS gets two changes in x509.c and its processor-specific code is switched off, lwIP gets one in tcp_in.c; the others are copied
as they are. With --lwip OUTPUT-FOLDER alone, a folder made before gets the change in lwIP.
"""
import re
import shutil
import sys
from pathlib import Path


# The pair record of CarPlay has certificates with an empty issuer and subject. Mbed TLS refuses those; an empty Name is
# valid DER and is read as no name. Nothing else changes.
def patch_x509_empty_name(source):
    anchor = """    /* don't use recursion, we'd risk stack overflow if not optimized */
    while (1) {
        /*
         * parse SET
         */"""
    if source.count(anchor) != 1:
        raise ValueError('Mbed TLS x509 name parser changed')
    return source.replace(anchor, """    /* NBT (CarPlay pair record): an empty Name is no name */
    if (*p == end) {
        return 0;
    }

""" + anchor)


# Old identities use UTCTime with a numeric offset, which RFC 5280 does not allow. Only the parsed date is normalized; the
# signed bytes and the expiry and signature checks stay as they are.
def patch_x509(source):
    anchor = "    /* len is 12 or 14 depending on year_len, plus optional trailing 'Z' */"
    if source.count(anchor) != 1:
        raise ValueError('Mbed TLS x509 time parser changed')
    extension = r'''
    /* NBT compatibility: legacy UTCTime YYMMDDHHMMSS+/-hhmm.
     * Normalize parsed fields only; raw certificate/TBS bytes stay untouched.
     * Scope deliberately excludes GeneralizedTime and missing seconds. */
    if (year_len == 2 && len == 17) {
        const unsigned char *s = *p;
        int hours, minutes, offset, day_minutes, days;
        static const int month_days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
        size_t i;
        if (s[12] != '+' && s[12] != '-') return MBEDTLS_ERR_X509_INVALID_DATE;
        for (i = 13; i < 17; ++i)
            if (s[i] < '0' || s[i] > '9') return MBEDTLS_ERR_X509_INVALID_DATE;
        hours = (s[13]-'0')*10 + s[14]-'0';
        minutes = (s[15]-'0')*10 + s[16]-'0';
        if (hours > 23 || minutes > 59) return MBEDTLS_ERR_X509_INVALID_DATE;
        ret = x509_parse_time(s, tm, 2);
        if (ret != 0) return ret;
        offset = hours*60 + minutes;
        day_minutes = tm->hour*60 + tm->min + (s[12] == '-' ? offset : -offset);
        if (day_minutes < 0) {
            day_minutes += 1440;
            if (--tm->day == 0) {
                if (--tm->mon == 0) { tm->mon = 12; --tm->year; }
                tm->day = month_days[tm->mon];
                if (tm->mon == 2 && tm->year % 4 == 0 &&
                    (tm->year % 100 != 0 || tm->year % 400 == 0)) ++tm->day;
            }
        } else if (day_minutes >= 1440) {
            day_minutes -= 1440;
            days = month_days[tm->mon];
            if (tm->mon == 2 && tm->year % 4 == 0 &&
                (tm->year % 100 != 0 || tm->year % 400 == 0)) ++days;
            if (++tm->day > days) {
                tm->day = 1;
                if (++tm->mon == 13) { tm->mon = 1; ++tm->year; }
            }
        }
        tm->hour = day_minutes / 60; tm->min = day_minutes % 60;
        *p += len;
        return 0;
    }

'''
    return source.replace(anchor, extension + anchor)


# A segment that comes out of order and reaches past the receive window was kept whole when it was the first of its kind
# (CVE-2026-147166). It is cut to the window here, as lwIP does with those that come in order; later an assertion ended the program.
def patch_tcp_in(source):
    if 'NBT: cut to the window' in source:
        return source
    if '\r\n' in source:
        return patch_tcp_in(source.replace('\r\n', '\n')).replace('\n', '\r\n')
    anchor = """#if TCP_QUEUE_OOSEQ
        /* We queue the segment on the ->ooseq queue. */
"""
    if source.count(anchor) != 1:
        raise ValueError('lwIP tcp_receive changed')
    return source.replace(anchor, """#if TCP_QUEUE_OOSEQ
        /* NBT: cut to the window before it is queued */
        if (TCP_SEQ_GT((u32_t)tcplen + seqno, pcb->rcv_nxt + (u32_t)pcb->rcv_wnd)) {
          if (TCPH_FLAGS(inseg.tcphdr) & TCP_FIN) {
            TCPH_FLAGS_SET(inseg.tcphdr, TCPH_FLAGS(inseg.tcphdr) & ~(unsigned int)TCP_FIN);
          }
          inseg.len = (u16_t)(pcb->rcv_nxt + pcb->rcv_wnd - seqno);
          if (TCPH_FLAGS(inseg.tcphdr) & TCP_SYN) {
            inseg.len -= 1;
          }
          pbuf_realloc(inseg.p, inseg.len);
          tcplen = TCP_TCPLEN(&inseg);
        }
        /* We queue the segment on the ->ooseq queue. */
""")


def patch_lwip(out):
    path = out / 'lwip/core/tcp_in.c'
    path.write_bytes(patch_tcp_in(path.read_bytes().decode('utf-8')).encode('utf-8'))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--lwip':
        return patch_lwip(Path(sys.argv[2]))
    if len(sys.argv) != 7:
        raise SystemExit(__doc__)
    tls, mono, lwip, opus, faad, out = map(Path, sys.argv[1:])
    version = tls / 'include/mbedtls/build_info.h'
    if not version.is_file() or '"3.6.7"' not in version.read_text('utf-8'):
        raise SystemExit('%s is not Mbed TLS 3.6.7 (the official release archive)' % tls)
    if not (mono / 'src/monocypher.c').is_file():
        raise SystemExit('%s is not Monocypher (no src/monocypher.c)' % mono)
    for folder, name, probe in ((lwip, 'lwIP', 'src/core/ipv6/ip6.c'), (opus, 'Opus', 'celt/celt.c'), (faad, 'FAAD2', 'libfaad/decoder.c')):
        if not (folder / probe).is_file():
            raise SystemExit('%s is not %s (no %s)' % (folder, name, probe))
    if out.exists() and any(out.iterdir()):
        raise SystemExit('%s is not empty' % out)
    for name in ('library', 'include'):
        shutil.copytree(tls / name, out / 'mbedtls' / name)
    shutil.copy(tls / 'LICENSE', out / 'mbedtls')
    shutil.copytree(mono / 'src', out / 'monocypher')
    for name in ('api', 'core', 'include', 'netif'):
        shutil.copytree(lwip / 'src' / name, out / 'lwip' / name)
    for name in ('celt', 'silk', 'src', 'include'):
        shutil.copytree(opus / name, out / 'opus' / name)
    for name in ('libfaad', 'include'):
        shutil.copytree(faad / name, out / 'faad2' / name)
    for folder, name in ((lwip, 'lwip'), (opus, 'opus'), (faad, 'faad2')):
        shutil.copy(folder / 'COPYING', out / name)

    x509 = out / 'mbedtls/library/x509.c'
    x509.write_bytes(patch_x509(patch_x509_empty_name(x509.read_bytes().decode('utf-8'))).encode('utf-8'))
    patch_lwip(out)
    config = out / 'mbedtls/include/mbedtls/mbedtls_config.h'
    text = config.read_bytes().decode('utf-8')
    for name in ('HAVE_ASM', 'AESNI_C', 'AESCE_C', 'PADLOCK_C'):
        text, n = re.subn(r'(?m)^#define MBEDTLS_%s$' % name, '/* off: MBEDTLS_%s */' % name, text)
        if n != 1:
            raise SystemExit('MBEDTLS_%s not found in mbedtls_config.h' % name)
    config.write_bytes(text.encode('utf-8'))
    print('ready:', out)


if __name__ == '__main__':
    main()
