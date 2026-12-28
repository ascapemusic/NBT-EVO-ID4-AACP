# SPDX-License-Identifier: GPL-3.0-only
"""Checks `nbt-carplay --chip` (on stdin): is the Apple chip's signature right for its own certificate?"""
import sys
from cryptography import x509
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, padding, utils
from cryptography.hazmat.primitives.serialization import pkcs7
v = dict(ln.split(" ", 1) for ln in sys.stdin.read().splitlines() if ln.split(" ")[0] in ("certificate", "challenge", "signature"))
cert, challenge, sig = (bytes.fromhex(v[k].strip()) for k in ("certificate", "challenge", "signature"))
try:
    c = pkcs7.load_der_pkcs7_certificates(cert)[0]
except ValueError:
    c = x509.load_der_x509_certificate(cert)
key = c.public_key()
h = hashes.SHA1() if len(challenge) == 20 else hashes.SHA256()
if isinstance(key, ec.EllipticCurvePublicKey):
    half = len(sig) // 2
    key.verify(utils.encode_dss_signature(int.from_bytes(sig[:half], "big"), int.from_bytes(sig[half:], "big")), challenge, ec.ECDSA(utils.Prehashed(h)))
else:
    key.verify(sig, challenge, padding.PKCS1v15(), utils.Prehashed(h))
print("OK: the signature fits the certificate (valid until %s)" % c.not_valid_after_utc.date())
