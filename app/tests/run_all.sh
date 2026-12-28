#!/bin/bash
# The whole host test suite, in WSL:  wsl -e bash app/tests/run_all.sh     (the log: /tmp/suite.log)
# No OpenSSL or ALSA development packages are needed, only the libraries themselves.
cd "$(dirname "$0")" || exit 1
cfg=../t_iap2_wifi.cfg; keep=$(mktemp); cp "$cfg" "$keep"        # a test writes this file again with other line ends
export OPENSSL_CFLAGS="-I/usr/include"
make -k -j${J:-6} LDLIBS="-lpthread -l:libssl.so.3 -l:libcrypto.so.3 -lm" check > /tmp/suite.log 2>&1; code=$?
cat "$keep" > "$cfg"; rm -f "$keep"
echo "make: $code   PASS: $(grep -c '\[PASS\]' /tmp/suite.log)   FAIL: $(grep -c '\[FAIL\]' /tmp/suite.log)"
grep -E '\[FAIL\]|Error [0-9]|RuntimeError|Error:' /tmp/suite.log | sort -u | head -20
exit $code
