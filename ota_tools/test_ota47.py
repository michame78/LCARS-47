#!/usr/bin/env python3
"""Host tests (no device, no network): real ECDSA signing + reference model of the
device pipeline + consistency with WaveshareDeskBot/Ota47.h.
Run:  python ota_tools/test_ota47.py      (also: --emit-fixtures DIR)"""
import importlib.util
import hashlib
import os
import random
import re
import stat
import struct
import sys
import tempfile
import unittest

if os.environ.get("TMPDIR"):
    tempfile.tempdir = os.environ["TMPDIR"]  # keep test keys out of the system temp dir
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
spec = importlib.util.spec_from_file_location("ota47_tool", os.path.join(HERE, "ota47_tool.py"))
T = importlib.util.module_from_spec(spec)
spec.loader.exec_module(T)
HEADER_H = open(os.path.join(ROOT, "WaveshareDeskBot", "Ota47.h"), encoding="utf-8").read()


def make_fw(n=8192, chip=9, seed=1, magic=0xE9):
    b = bytearray(random.Random(seed).randbytes(n))
    b[0], b[1] = magic, 3
    struct.pack_into("<H", b, 12, chip)
    return bytes(b)


def flip(data, off, bit=1):
    d = bytearray(data)
    d[off] ^= bit
    return bytes(d)


def _w(path, data):
    with open(path, "wb") as f:
        f.write(data)


class Base(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        c = T._crypto()
        cls.priv = c["ec"].generate_private_key(c["ec"].SECP256R1())
        cls.other = c["ec"].generate_private_key(c["ec"].SECP256R1())
        cls.pub = T.pub_bytes(cls.priv)
        cls.fw = make_fw()

    def pkg(self, fw=None, version=5, **kw):
        return T.build_package(fw or self.fw, self.priv, version, check=False, **kw)

    def run_ota(self, data, chunk=1436, **kw):
        kw.setdefault("running", 4)
        r, s = T.verify_package(data, self.pub, chunk=chunk, **kw)
        return r, s

    def expect(self, data, code, written_empty=False, **kw):
        r, s = self.run_ota(data, **kw)
        self.assertEqual(r, code)
        self.assertFalse(s.activated)
        if written_empty:
            self.assertEqual(len(s.written), 0, "flash must stay untouched")


class Format(unittest.TestCase):
    def test_offsets_and_constants_match_cpp(self):
        for k, v in T.OFFSETS.items():
            m = re.search(r"kOff%s\s*=\s*(\d+)" % k, HEADER_H)
            self.assertIsNotNone(m, k)
            self.assertEqual(int(m.group(1)), v, k)
        for k, v in dict(HeaderSize=T.HEADER, SigSize=T.SIG, PrefixSize=T.PREFIX, ImageProbe=T.PROBE,
                         Format=T.FORMAT, MinImage=T.MIN_FW).items():
            self.assertEqual(int(re.search(r"k%s\s*=\s*(\d+)" % k, HEADER_H).group(1)), v, k)
        self.assertIn("kSlotBytes = 0x300000", HEADER_H)
        self.assertIn("kFlashBytes = 0x1000000", HEADER_H)
        self.assertIn("kChipEsp32S3 = 9", HEADER_H)
        self.assertIn("{'L', 'C', '4', '7', 'O', 'T', 'A', '1'}", HEADER_H)

    def test_result_codes_and_names_match_cpp(self):
        enum = HEADER_H[HEADER_H.index("enum Result"):HEADER_H.index("inline const char* name")]
        cpp = {k: int(v) for k, v in re.findall(r"\bk(\w+)\s*=\s*(\d+)", enum)}
        self.assertEqual(cpp, T.CODES)
        names = dict(re.findall(r'case k(\w+): return "(\w+)";', HEADER_H))
        self.assertEqual(names, T.NAMES)

    def test_header_layout(self):
        h = T.pack_header(8192, 7, b"\x11" * 32)
        self.assertEqual(len(h), 128)
        self.assertEqual(h[:8], b"LC47OTA1")
        self.assertEqual(struct.unpack_from("<I", h, 16)[0], 8192)
        self.assertEqual(struct.unpack_from("<I", h, 20)[0], 7)
        self.assertEqual(h[64:96], b"\x11" * 32)


class Good(Base):
    def test_valid_all_chunk_sizes(self):
        data = self.pkg()
        for chunk in (1, 7, 191, 192, 193, 1436, len(data)):
            r, s = self.run_ota(data, chunk=chunk)
            self.assertEqual(r, "Ok", chunk)
            self.assertTrue(s.activated)
            self.assertEqual(bytes(s.written), self.fw)

    def test_max_size_image(self):
        fw = make_fw(T.SLOT, seed=3)
        r, s = self.run_ota(self.pkg(fw), chunk=65536)
        self.assertEqual(r, "Ok")
        self.assertEqual(len(s.written), 0x300000)


class Bad(Base):
    def test_signature(self):
        d = self.pkg()
        self.expect(flip(d, T.HEADER), "BadSignature", True)           # r
        self.expect(flip(d, T.PREFIX - 1), "BadSignature", True)       # s
        self.expect(d[:T.HEADER] + bytes(64) + d[T.PREFIX:], "BadSignature", True)  # r=s=0
        self.expect(flip(d, T.OFFSETS["FwSize"]), "BadSignature", True)  # header edited
        self.expect(flip(d, T.OFFSETS["Sha"]), "BadSignature", True)
        self.expect(flip(d, T.OFFSETS["Version"] + 1), "BadSignature", True)
        wrong = T.build_package(self.fw, self.other, 5, check=False)
        self.expect(wrong, "BadSignature", True)

    def test_content(self):
        d = self.pkg()
        self.expect(flip(d, T.PREFIX + 100), "BadHash")                 # body, after probe
        self.expect(flip(d, len(d) - 1), "BadHash")
        self.expect(flip(d, T.PREFIX), "BadImage", True)                # image magic, before 1st write
        self.expect(flip(d, T.PREFIX + 12, 8), "BadImage", True)        # chip id inside image
        bad_sha = T.pack_header(len(self.fw), 5, hashlib.sha256(b"x").digest())
        signed = bad_sha + T.sign_raw(self.priv, bad_sha) + self.fw     # authentic header, other image
        self.expect(signed, "BadHash")

    def test_image_chip_and_magic_signed(self):
        for fw in (make_fw(chip=5), make_fw(magic=0x7F)):
            self.expect(self.pkg(fw), "BadImage", True)

    def test_sizes(self):
        d = self.pkg()
        self.expect(d[:-1], "Truncated")
        self.expect(d[:T.PREFIX + 5], "Truncated")
        self.expect(d[:T.PREFIX - 1], "Truncated", True)
        self.expect(b"", "NoFile", True)
        self.expect(d + b"\0", "Trailing")
        self.expect(d + d, "Trailing")
        self.expect(self.pkg(make_fw(T.SLOT + 1)), "BadSize", True)    # signed, but > slot
        self.expect(self.pkg(make_fw(4095)), "BadSize", True)
        with self.assertRaises(T.OtaError):                             # tool refuses too
            T.build_package(make_fw(T.SLOT + 1), self.priv, 5)
        with self.assertRaises(T.OtaError):
            T.build_package(make_fw(chip=5), self.priv, 5)

    def test_target_board(self):
        self.expect(self.pkg(board="OTHER-BOARD"), "BoardMismatch", True)
        self.expect(self.pkg(chip=5), "BoardMismatch", True)
        self.expect(self.pkg(slot=0x200000), "BoardMismatch", True)
        self.expect(self.pkg(flash=0x800000), "BoardMismatch", True)
        self.expect(self.pkg(), "BoardMismatch", True, board="OTHER-BOARD")

    def test_version(self):
        self.expect(self.pkg(version=4), "OldVersion", True)
        self.expect(self.pkg(version=1), "OldVersion", True)
        self.assertEqual(self.run_ota(self.pkg(version=5))[0], "Ok")

    def test_header_fields(self):
        self.expect(self.pkg(flags=1), "BadHeader", True)
        self.expect(self.pkg(reserved=b"\1" + bytes(31)), "BadHeader", True)
        self.expect(self.pkg(fmt=2), "BadHeader", True)
        self.expect(self.pkg(magic=b"LC47OTA2"), "BadMagic", True)
        self.expect(b"\xff" * 400, "BadMagic", True)

    def test_no_key_fails_closed(self):
        r, s = T.verify_package(self.pkg(), self.pub, running=4, key_present=False)
        self.assertEqual(r, "NoKey")
        self.assertEqual(len(s.written), 0)
        self.assertFalse(s.activated)

    def test_errors_are_sticky(self):
        s = T.RefSession(self.pub, running=4)
        s.begin()
        self.assertEqual(s.feed(b"\xff" * 192), "BadMagic")
        self.assertEqual(s.feed(self.pkg()), "BadMagic")
        self.assertEqual(s.finish(), "BadMagic")
        self.assertFalse(s.activated)


class Tool(unittest.TestCase):
    def test_genkey_sign_verify_cli(self):
        with tempfile.TemporaryDirectory() as td:
            priv, hdr = os.path.join(td, "k.pem"), os.path.join(td, "OtaPublic.h")
            self.assertEqual(T.main(["genkey", "--private", priv, "--header", hdr,
                                     "--running-version", "4"]), 0)
            if os.name != "nt":
                self.assertEqual(stat.S_IMODE(os.stat(priv).st_mode), 0o600)
            text = open(hdr).read()
            self.assertNotIn("PRIVATE", text)
            self.assertIn("kOta47PublicKey[65]", text)
            self.assertIn("OTA47_RUNNING_VERSION 4u", text)
            self.assertEqual(T.main(["genkey", "--private", priv, "--header", hdr + "2"]), 2)  # no overwrite
            self.assertEqual(T.main(["genkey", "--private", os.path.join(td, "n.pem"), "--header", hdr]), 2)
            fw, out = os.path.join(td, "app.bin"), os.path.join(td, "app.ota47")
            _w(fw, make_fw(20000, seed=9))
            self.assertEqual(T.main(["sign", "--key", priv, "--version", "5", "--in", fw, "--out", out]), 0)
            self.assertEqual(T.main(["verify", "--pub", hdr, "--running-version", "4", out]), 0)
            self.assertEqual(T.main(["verify", "--pub", hdr, "--running-version", "5", out]), 1)  # replay
            _w(fw, b"not an image" * 1000)
            self.assertEqual(T.main(["sign", "--key", priv, "--version", "6", "--in", fw,
                                     "--out", out + "x"]), 2)
            self.assertFalse(os.path.exists(out + "x"))

    def test_refuses_key_inside_git_tree(self):
        with tempfile.TemporaryDirectory() as td:
            os.mkdir(os.path.join(td, ".git"))
            rc = T.main(["genkey", "--private", os.path.join(td, "k.pem"), "--header", os.path.join(td, "h.h")])
            self.assertEqual(rc, 2)
            self.assertFalse(os.path.exists(os.path.join(td, "k.pem")))


class Integration(unittest.TestCase):
    """Static checks that the web wiring stays fail-closed."""

    def test_wiring(self):
        from pathlib import Path
        sketch = Path(ROOT) / "WaveshareDeskBot"
        web = (sketch / "DeskBotWeb.cpp").read_text(encoding="utf-8")
        cpp = (sketch / "Ota47.cpp").read_text(encoding="utf-8")
        self.assertIn('ota47Attach(server, [] { return allowed() && !uxQueueMessagesWaiting(requests) && server.header("X-LCARS") == "47"; });', web)
        self.assertNotIn("Update.", cpp)                    # no Update.end() auto-activation
        self.assertNotIn("HTTPClient", cpp)                 # no download code
        self.assertEqual(cpp.count("esp_ota_set_boot_partition"), 1)
        self.assertIn("OTA47_HAVE_KEY_FILE 0", cpp)         # missing OtaPublic.h => disabled
        pub = (sketch / "OtaPublic.h").read_text(encoding="utf-8")
        self.assertIn("kOta47PublicKey", pub)
        self.assertNotIn("PRIVATE KEY", pub)
        self.assertIn("gAllowed() && esp_ota_set_boot_partition", cpp)
        self.assertNotIn("gSession->finish()", cpp.split("void onDone()")[0])


def emit_fixtures(d):
    os.makedirs(d, exist_ok=True)
    c = T._crypto()
    priv = c["ec"].generate_private_key(c["ec"].SECP256R1())
    fw = make_fw(8192, seed=42)
    open(os.path.join(d, "good.ota47"), "wb").write(T.build_package(fw, priv, 7))
    open(os.path.join(d, "meta.txt"), "w").write(
        "fwSize=%d\nversion=7\nsha=%s\nboard=%s\n" % (len(fw), hashlib.sha256(fw).hexdigest(), T.BOARD))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--emit-fixtures":
        emit_fixtures(sys.argv[2])
    else:
        unittest.main(verbosity=1)