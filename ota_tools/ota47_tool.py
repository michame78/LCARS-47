#!/usr/bin/env python3
"""LCARS 47 offline OTA tool: genkey / sign / verify (reference model of the device).

Requires the 'cryptography' package. Never prints private key material.
Package: header(128) | signature(64, raw r||s over SHA-256(header)) | firmware.
Run with:  python ota47_tool.py <command> ...
"""
import argparse
import hashlib
import os
import re
import struct
import sys

MAGIC = b"LC47OTA1"
HEADER, SIG, PREFIX = 128, 64, 192
FORMAT, CHIP_S3 = 1, 9
SLOT, FLASH, MIN_FW, PROBE = 0x300000, 0x1000000, 4096, 16
BOARD = "LCARS47-WS-ESP32S3"  # keep equal to OTA47_BOARD in Ota47.cpp
OFFSETS = dict(Magic=0, Format=8, HeaderSize=10, Chip=12, Flags=14, FwSize=16,
               Version=20, Slot=24, Flash=28, Board=32, Sha=64, Reserved=96)
# name -> code, identical to enum ota47::Result in Ota47.h (checked by tests)
CODES = dict(Ok=0, NoKey=1, NotAllowed=2, Busy=3, BadMagic=10, BadHeader=11,
             BadSignature=12, BoardMismatch=13, BadSize=14, OldVersion=15,
             Truncated=20, Trailing=21, BadHash=22, BadImage=23, NoFile=24,
             Aborted=25, NoSlot=30, Flash=31, Activate=32)
NAMES = dict(Ok="OK", NoKey="NO_KEY", NotAllowed="NOT_ALLOWED", Busy="BUSY",
             BadMagic="BAD_MAGIC", BadHeader="BAD_HEADER", BadSignature="BAD_SIGNATURE",
             BoardMismatch="BOARD_MISMATCH", BadSize="BAD_SIZE", OldVersion="OLD_VERSION",
             Truncated="TRUNCATED", Trailing="TRAILING", BadHash="BAD_HASH",
             BadImage="BAD_IMAGE", NoFile="NO_FILE", Aborted="ABORTED", NoSlot="NO_SLOT",
             Flash="FLASH_ERROR", Activate="ACTIVATE_ERROR")


class OtaError(Exception):
    pass


def _read(path):
    with open(path, "rb") as f:
        return f.read()


def _crypto():
    try:
        from cryptography.exceptions import InvalidSignature
        from cryptography.hazmat.primitives import hashes, serialization
        from cryptography.hazmat.primitives.asymmetric import ec
        from cryptography.hazmat.primitives.asymmetric.utils import (
            decode_dss_signature, encode_dss_signature)
    except ImportError:
        raise OtaError("missing Python package 'cryptography' (pip install cryptography)")
    return locals()


def pack_header(fw_size, version, sha, board=BOARD, chip=CHIP_S3, slot=SLOT,
                flash=FLASH, flags=0, reserved=b"\0" * 32, fmt=FORMAT, magic=MAGIC):
    b = board.encode()
    if len(b) > 31:
        raise OtaError("board id longer than 31 bytes")
    h = struct.pack("<8sHHHHIIII32s32s32s", magic, fmt, HEADER, chip, flags, fw_size,
                    version, slot, flash, b.ljust(32, b"\0"), sha, reserved)
    assert len(h) == HEADER
    return h


def sign_raw(priv, header):
    c = _crypto()
    der = priv.sign(header, c["ec"].ECDSA(c["hashes"].SHA256()))
    r, s = c["decode_dss_signature"](der)
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def load_private(path, pass_env=None):
    c = _crypto()
    pw = os.environ[pass_env].encode() if pass_env else None
    with open(path, "rb") as f:
        return c["serialization"].load_pem_private_key(f.read(), pw)


def pub_bytes(priv_or_pub):
    c = _crypto()
    pub = priv_or_pub.public_key() if hasattr(priv_or_pub, "public_key") else priv_or_pub
    return pub.public_bytes(c["serialization"].Encoding.X962,
                            c["serialization"].PublicFormat.UncompressedPoint)


def check_image(fw):
    if len(fw) < MIN_FW or len(fw) > SLOT:
        raise OtaError("image size %d outside %d..%d" % (len(fw), MIN_FW, SLOT))
    if fw[0] != 0xE9 or not 1 <= fw[1] <= 16:
        raise OtaError("not an ESP32 app image (magic/segments)")
    if struct.unpack_from("<H", fw, 12)[0] != CHIP_S3:
        raise OtaError("image chip id is not ESP32-S3")


def build_package(fw, priv, version, board=BOARD, check=True, **kw):
    if check:
        check_image(fw)
        if not 1 <= version <= 0xFFFFFFFF:
            raise OtaError("version must be 1..4294967295")
    hdr = pack_header(len(fw), version, hashlib.sha256(fw).digest(), board=board, **kw)
    return hdr + sign_raw(priv, hdr) + fw


def _ecdsa_ok(pub65, signed_data, sig):  # signed_data = the 128 B header (SHA-256 applied inside verify)
    c = _crypto()
    try:
        pub = c["ec"].EllipticCurvePublicKey.from_encoded_point(c["ec"].SECP256R1(), pub65)
        r, s = int.from_bytes(sig[:32], "big"), int.from_bytes(sig[32:], "big")
        pub.verify(c["encode_dss_signature"](r, s), signed_data, c["ec"].ECDSA(c["hashes"].SHA256()))
        return True
    except (c["InvalidSignature"], ValueError):
        return False


class RefSession:
    """Python model of ota47::Session (same checks, same order, same codes)."""

    def __init__(self, pub65, board=BOARD, running=1, slot=SLOT, flash=FLASH, chip=CHIP_S3,
                 key_present=True):
        self.pub, self.board, self.running = pub65, board, running
        self.slot, self.flash, self.chip, self.key = slot, flash, chip, key_present
        self.buf, self.got, self.probe, self.written = b"", 0, b"", bytearray()
        self.state, self.err, self.opened, self.activated = "idle", "Ok", False, False
        self.sha = hashlib.sha256()

    def _fail(self, name):
        if self.state != "failed":
            self.err = name
        self.state = "failed"
        return self.err

    def begin(self):
        if not self.key:
            return self._fail("NoKey")
        self.state = "header"
        return "Ok"

    def feed(self, d):
        if self.state == "failed":
            return self.err
        d = bytes(d)
        while d:
            if self.state == "header":
                take = d[:PREFIX - len(self.buf)]
                self.buf += take
                d = d[len(take):]
                if len(self.buf) == PREFIX:
                    r = self._header()
                    if r != "Ok":
                        return self._fail(r)
                    self.state = "body"
                continue
            if len(d) > self.fw_size - self.got:
                return self._fail("Trailing")
            if self.got < PROBE:
                k = d[:PROBE - self.got]
                self.probe += k
                self.got += len(k)
                d = d[len(k):]
                if self.got == PROBE:
                    p = self.probe
                    if p[0] != 0xE9 or p[1] == 0 or p[1] > 16 or struct.unpack_from("<H", p, 12)[0] != self.chip:
                        return self._fail("BadImage")
                    self.opened = True
                    self.sha.update(p)
                    self.written += p
                continue
            self.sha.update(d)
            self.written += d
            self.got += len(d)
            d = b""
        return "Ok"

    def _header(self):
        h = self.buf[:HEADER]
        if h[:8] != MAGIC:
            return "BadMagic"
        fmt, hs, chip, flags, fw, ver, slot, flash = struct.unpack_from("<HHHHIIII", h, 8)
        board_raw = h[32:64]
        board = board_raw.split(b"\0", 1)[0]
        if (fmt != FORMAT or hs != HEADER or flags != 0 or any(h[96:128]) or not board
                or b"\0" not in board_raw or any(board_raw[len(board):])):
            return "BadHeader"
        if not _ecdsa_ok(self.pub, h, self.buf[HEADER:PREFIX]):
            return "BadSignature"
        if chip != self.chip or slot != self.slot or flash != self.flash or board != self.board.encode():
            return "BoardMismatch"
        if fw < MIN_FW or fw > self.slot:
            return "BadSize"
        if ver <= self.running:
            return "OldVersion"
        self.fw_size, self.want_sha = fw, h[64:96]
        self.got = 0
        return "Ok"

    def finish(self):
        if self.state == "failed":
            return self.err
        if self.state == "header":
            return self._fail("NoFile" if not self.buf else "Truncated")
        if self.got != self.fw_size:
            return self._fail("Truncated")
        if self.sha.digest() != self.want_sha:
            return self._fail("BadHash")
        self.activated, self.state = True, "done"
        return "Ok"


def verify_package(data, pub65, chunk=1436, **kw):
    s = RefSession(pub65, **kw)
    r = s.begin()
    for i in range(0, len(data), chunk):
        if r != "Ok":
            break
        r = s.feed(data[i:i + chunk])
    if r == "Ok":
        r = s.finish()
    return r, s


def read_pub(path):
    raw = _read(path)
    if raw.lstrip()[:1] == b"-":
        return pub_bytes(_crypto()["serialization"].load_pem_public_key(raw))
    m = re.search(rb"kOta47PublicKey\[65\]\s*=\s*\{([^}]*)\}", raw)
    if not m:
        raise OtaError("no kOta47PublicKey in " + path)
    key = bytes(int(x, 16) for x in re.findall(rb"0x([0-9a-fA-F]{2})", m.group(1)))
    if len(key) != 65 or key[0] != 4:
        raise OtaError("bad public key array")
    return key


def _inside_git(path):
    p = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.exists(os.path.join(p, ".git")):
            return True
        q = os.path.dirname(p)
        if q == p:
            return False
        p = q


def cmd_genkey(a):
    c = _crypto()
    if _inside_git(a.private) and not a.allow_in_repo:
        raise OtaError("private key path is inside a git work tree; choose another directory")
    if os.path.exists(a.header) and not a.force:
        raise OtaError(a.header + " exists (use --force)")
    key = c["ec"].generate_private_key(c["ec"].SECP256R1())
    enc = (c["serialization"].BestAvailableEncryption(os.environ[a.pass_env].encode())
           if a.pass_env else c["serialization"].NoEncryption())
    pem = key.private_bytes(c["serialization"].Encoding.PEM,
                            c["serialization"].PrivateFormat.PKCS8, enc)
    fd = os.open(a.private, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)  # never overwrite
    with os.fdopen(fd, "wb") as f:
        f.write(pem)
    pub = pub_bytes(key)
    rows = ",\n".join("  " + ", ".join("0x%02x" % b for b in pub[i:i + 12]) for i in range(0, 65, 12))
    with open(a.header, "w", newline="\n") as f:
        f.write("// PUBLIC key only (P-256, uncompressed). Generated by ota47_tool.py genkey.\n"
                "#pragma once\n#include <stdint.h>\n"
                "// Must equal the --version this build is signed as; bump per release.\n"
                "#define OTA47_RUNNING_VERSION %du\n"
                "static const uint8_t kOta47PublicKey[65] = {\n%s\n};\n" % (a.running_version, rows))
    print("private key written (mode 0600):", a.private)
    print("public header written:", a.header)
    if not a.pass_env:
        print("WARNING: private key is NOT encrypted; keep it offline.", file=sys.stderr)


def cmd_sign(a):
    priv = load_private(a.key, a.pass_env)
    fw = _read(a.input)
    pkg = build_package(fw, priv, a.version, board=a.board)
    r, _ = verify_package(pkg, pub_bytes(priv), running=a.version - 1, board=a.board)
    if r != "Ok":
        raise OtaError("self-check failed: " + NAMES[r])
    with open(a.output, "wb") as f:
        f.write(pkg)
    print("wrote %s (%d B, firmware %d B, version %d, sha256 %s)" % (
        a.output, len(pkg), len(fw), a.version, hashlib.sha256(fw).hexdigest()))


def cmd_verify(a):
    r, _ = verify_package(_read(a.input), read_pub(a.pub), chunk=a.chunk,
                          running=a.running_version, board=a.board)
    print("OTA %d %s" % (CODES[r], NAMES[r]))
    return 0 if r == "Ok" else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("genkey")
    g.add_argument("--private", required=True)
    g.add_argument("--header", required=True, help="OtaPublic.h to write")
    g.add_argument("--running-version", type=int, default=1)
    g.add_argument("--pass-env", help="env var NAME holding the key passphrase")
    g.add_argument("--force", action="store_true")
    g.add_argument("--allow-in-repo", action="store_true")
    s = sub.add_parser("sign")
    s.add_argument("--key", required=True)
    s.add_argument("--version", type=int, required=True)
    s.add_argument("--in", dest="input", required=True)
    s.add_argument("--out", dest="output", required=True)
    s.add_argument("--board", default=BOARD)
    s.add_argument("--pass-env")
    v = sub.add_parser("verify")
    v.add_argument("--pub", required=True, help="OtaPublic.h or public PEM")
    v.add_argument("--running-version", type=int, default=1)
    v.add_argument("--board", default=BOARD)
    v.add_argument("--chunk", type=int, default=1436)
    v.add_argument("input")
    a = p.parse_args(argv)
    try:
        return {"genkey": cmd_genkey, "sign": cmd_sign, "verify": cmd_verify}[a.cmd](a) or 0
    except (OtaError, OSError, KeyError) as e:
        print("ERROR:", e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
