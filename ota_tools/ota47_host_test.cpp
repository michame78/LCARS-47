// Host test of the REAL ota47::Session (WaveshareDeskBot/Ota47.h), no ESP32 needed.
// The signature check is a keyed-hash mock (real ECDSA is covered by test_ota47.py);
// everything else (state machine, order of checks, flash/activation) is the shipped code.
// Build: g++ -std=c++17 -Wall -Wextra -o ota47_host_test ota47_host_test.cpp
// Run:   ./ota47_host_test [fixtures_dir]   (fixtures: python test_ota47.py --emit-fixtures DIR)
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "../WaveshareDeskBot/Ota47.h"

using namespace ota47;
typedef std::vector<uint8_t> Bytes;

struct Sha {  // compact SHA-256 for the test only
  uint32_t h[8]; uint8_t b[64]; uint64_t n; size_t l;
  static uint32_t R(uint32_t x, int s) { return (x >> s) | (x << (32 - s)); }
  void start() {
    static const uint32_t i[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(h, i, 32); n = 0; l = 0;
  }
  void block(const uint8_t* p) {
    static const uint32_t k[64] = {
      0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
      0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
      0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
      0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++) w[i] = uint32_t(p[4*i]) << 24 | uint32_t(p[4*i+1]) << 16 | uint32_t(p[4*i+2]) << 8 | p[4*i+3];
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = R(w[i-15], 7) ^ R(w[i-15], 18) ^ (w[i-15] >> 3), s1 = R(w[i-2], 17) ^ R(w[i-2], 19) ^ (w[i-2] >> 10);
      w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    memcpy(a, h, 32);
    for (int i = 0; i < 64; i++) {
      uint32_t t1 = a[7] + (R(a[4], 6) ^ R(a[4], 11) ^ R(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + k[i] + w[i];
      uint32_t t2 = (R(a[0], 2) ^ R(a[0], 13) ^ R(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
      a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += a[i];
  }
  void update(const uint8_t* d, size_t len) {
    n += len;
    while (len--) { b[l++] = *d++; if (l == 64) { block(b); l = 0; } }
  }
  void finish(uint8_t* out) {
    uint64_t bits = n * 8; uint8_t pad = 0x80;
    update(&pad, 1); pad = 0;
    while (l != 56) update(&pad, 1);
    uint8_t len[8]; for (int i = 0; i < 8; i++) len[i] = uint8_t(bits >> (56 - 8 * i));
    update(len, 8);
    for (int i = 0; i < 8; i++) { out[4*i] = h[i] >> 24; out[4*i+1] = h[i] >> 16; out[4*i+2] = h[i] >> 8; out[4*i+3] = h[i]; }
  }
};

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void mac(const uint8_t* d, uint8_t out[32]) {  // mock "signature" = SHA256("test-key" || digest)
  Sha s; s.start(); s.update((const uint8_t*)"test-key", 8); s.update(d, 32); s.finish(out);
}

struct Mock : Platform {
  bool key = true, failWrite = false, activateOk = true;
  uint32_t slot = kSlotBytes;
  Result beginR = kOk, endR = kOk;
  Bytes flash;
  int begins = 0, aborts = 0, activations = 0, ends = 0;
  Sha sha;
  bool keyPresent() override { return key; }
  bool verify(const uint8_t d[32], const uint8_t s[64]) override {
    uint8_t m[32]; mac(d, m);
    return !memcmp(m, s, 32) && !memcmp(m, s + 32, 32);
  }
  void shaStart() override { sha.start(); }
  void shaUpdate(const uint8_t* d, size_t n) override { sha.update(d, n); }
  void shaFinish(uint8_t o[32]) override { sha.finish(o); }
  uint32_t slotBytes() override { return slot; }
  Result slotBegin() override { begins++; return beginR; }
  bool slotWrite(const uint8_t* d, size_t n) override {
    if (failWrite) return false;
    flash.insert(flash.end(), d, d + n); return true;
  }
  Result slotEnd() override { ends++; return endR; }
  bool slotActivate() override { if (activateOk) activations++; return activateOk; }
  void slotAbort() override { aborts++; }
};

static const Target kT = {"LCARS47-WS-ESP32S3", kChipEsp32S3, kSlotBytes, kFlashBytes, 4};

static Bytes makeFw(size_t n, uint16_t chip = kChipEsp32S3, uint8_t magic = 0xE9) {
  Bytes f(n); uint32_t x = 12345;
  for (auto& b : f) { x = x * 1664525u + 1013904223u; b = uint8_t(x >> 24); }
  f[0] = magic; f[1] = 3; f[12] = uint8_t(chip); f[13] = uint8_t(chip >> 8);
  return f;
}
struct Opt {
  const char* board = "LCARS47-WS-ESP32S3"; uint16_t chip = kChipEsp32S3, flags = 0, fmt = kFormat;
  uint32_t version = 5, slot = kSlotBytes, flash = kFlashBytes; int resv = 0; const char* magic = "LC47OTA1";
  bool badSha = false;
};
static void w16(Bytes& b, size_t o, uint16_t v) { b[o] = uint8_t(v); b[o+1] = uint8_t(v >> 8); }
static void w32(Bytes& b, size_t o, uint32_t v) { for (int i = 0; i < 4; i++) b[o+i] = uint8_t(v >> (8*i)); }
static Bytes package(const Bytes& fw, Opt o = Opt()) {
  Bytes p(kPrefixSize, 0);
  memcpy(&p[0], o.magic, 8); w16(p, kOffFormat, o.fmt); w16(p, kOffHeaderSize, kHeaderSize);
  w16(p, kOffChip, o.chip); w16(p, kOffFlags, o.flags); w32(p, kOffFwSize, uint32_t(fw.size()));
  w32(p, kOffVersion, o.version); w32(p, kOffSlot, o.slot); w32(p, kOffFlash, o.flash);
  memcpy(&p[kOffBoard], o.board, strlen(o.board));
  Sha s; s.start(); s.update(fw.data(), fw.size()); s.finish(&p[kOffSha]);
  if (o.badSha) p[kOffSha] ^= 1;
  if (o.resv) p[kOffReserved + 3] = 1;
  uint8_t d[32]; s.start(); s.update(p.data(), kHeaderSize); s.finish(d);
  uint8_t m[32]; mac(d, m); memcpy(&p[kHeaderSize], m, 32); memcpy(&p[kHeaderSize + 32], m, 32);
  p.insert(p.end(), fw.begin(), fw.end());
  return p;
}
static Result run(Mock& m, const Bytes& d, size_t chunk = 1436, Target t = kT) {
  Session s(m, t);
  Result r = s.begin();
  for (size_t i = 0; r == kOk && i < d.size(); i += chunk) r = s.feed(d.data() + i, d.size() - i < chunk ? d.size() - i : chunk);
  if (r == kOk) r = s.finish();
  return r;
}
static Result runOn(const Bytes& d, size_t chunk = 1436) { Mock m; return run(m, d, chunk); }
static void rejected(const Bytes& d, Result want, bool noWrites, const char* what) {
  Mock m; Result r = run(m, d);
  if (r != want || m.activations || (noWrites && (m.begins || !m.flash.empty()))) {
    fails++; printf("FAIL %s: got %s want %s act=%d begins=%d flash=%zu\n", what, name(r), name(want), m.activations, m.begins, m.flash.size());
  }
  checks++;
  if (m.begins && !m.aborts) { fails++; printf("FAIL %s: slot opened but not aborted\n", what); }
}

int main(int argc, char** argv) {
  Bytes fw = makeFw(8192), good = package(fw);
  // good package, all chunk sizes, exact flash content, activated exactly once
  for (size_t c : {size_t(1), size_t(7), size_t(191), size_t(192), size_t(193), size_t(1436), good.size()}) {
    Mock m; Result r = run(m, good, c);
    CHECK(r == kOk && m.activations == 1 && m.flash == fw && m.ends == 1 && m.aborts == 0);
  }
  { Bytes big = makeFw(kSlotBytes); Mock m; CHECK(run(m, package(big), 65536) == kOk && m.flash.size() == kSlotBytes); }
  // signature
  for (size_t off : {size_t(kHeaderSize), size_t(kPrefixSize - 1), size_t(kOffFwSize), size_t(kOffSha), size_t(kOffVersion)}) {
    Bytes b = good; b[off] ^= 1; rejected(b, kBadSignature, true, "signature");
  }
  // content
  { Bytes b = good; b[kPrefixSize + 100] ^= 1; rejected(b, kBadHash, false, "body flip"); }
  { Bytes b = good; b.back() ^= 1; rejected(b, kBadHash, false, "last byte flip"); }
  { Bytes b = good; b[kPrefixSize] ^= 1; rejected(b, kBadImage, true, "image magic"); }
  { Bytes b = good; b[kPrefixSize + 12] ^= 8; rejected(b, kBadImage, true, "image chip id"); }
  rejected(package(fw, [] { Opt o; o.badSha = true; return o; }()), kBadHash, false, "header sha != body");
  rejected(package(makeFw(8192, 5)), kBadImage, true, "signed image for other chip");
  rejected(package(makeFw(8192, kChipEsp32S3, 0x7F)), kBadImage, true, "signed image bad magic");
  // sizes
  rejected(Bytes(good.begin(), good.end() - 1), kTruncated, false, "truncated by 1");
  rejected(Bytes(good.begin(), good.begin() + kPrefixSize + 5), kTruncated, true, "truncated in probe");
  rejected(Bytes(good.begin(), good.begin() + kPrefixSize - 1), kTruncated, true, "truncated header");
  rejected(Bytes(), kNoFile, true, "empty");
  { Bytes b = good; b.push_back(0); rejected(b, kTrailing, false, "1 trailing byte"); }
  { Bytes b = good; b.insert(b.end(), good.begin(), good.end()); rejected(b, kTrailing, false, "double"); }
  rejected(package(makeFw(kSlotBytes + 1)), kBadSize, true, "> slot");
  rejected(package(makeFw(4095)), kBadSize, true, "< min");
  // target board / version / header fields
  rejected(package(fw, [] { Opt o; o.board = "OTHER"; return o; }()), kBoardMismatch, true, "board");
  rejected(package(fw, [] { Opt o; o.chip = 5; return o; }()), kBoardMismatch, true, "chip");
  rejected(package(fw, [] { Opt o; o.slot = 0x200000; return o; }()), kBoardMismatch, true, "slot");
  rejected(package(fw, [] { Opt o; o.flash = 0x800000; return o; }()), kBoardMismatch, true, "flash");
  rejected(package(fw, [] { Opt o; o.version = 4; return o; }()), kOldVersion, true, "equal version");
  rejected(package(fw, [] { Opt o; o.version = 1; return o; }()), kOldVersion, true, "older version");
  rejected(package(fw, [] { Opt o; o.flags = 1; return o; }()), kBadHeader, true, "flags");
  rejected(package(fw, [] { Opt o; o.resv = 1; return o; }()), kBadHeader, true, "reserved");
  rejected(package(fw, [] { Opt o; o.fmt = 2; return o; }()), kBadHeader, true, "format");
  rejected(package(fw, [] { Opt o; o.magic = "LC47OTA2"; return o; }()), kBadMagic, true, "magic");
  // fail closed without key; wrong slot layout; flash/activate errors
  { Mock m; m.key = false; Result r = run(m, good); CHECK(r == kNoKey && m.begins == 0 && m.flash.empty() && !m.activations); }
  { Mock m; m.slot = 0x200000; CHECK(run(m, good) == kNoSlot && m.flash.empty() && !m.activations); }
  { Mock m; m.slot = 0; CHECK(run(m, good) == kNoSlot); }
  { Mock m; m.failWrite = true; CHECK(run(m, good) == kFlash && !m.activations && m.aborts == 1); }
  { Mock m; m.beginR = kFlash; CHECK(run(m, good) == kFlash && !m.activations); }
  { Mock m; m.endR = kBadImage; CHECK(run(m, good) == kBadImage && !m.activations); }
  { Mock m; m.activateOk = false; CHECK(run(m, good) == kActivate && !m.activations); }
  // sticky errors, abort, double use
  { Mock m; Session s(m, kT); s.begin(); Bytes junk(kPrefixSize, 0xFF);
    CHECK(s.feed(junk.data(), junk.size()) == kBadMagic && s.feed(good.data(), good.size()) == kBadMagic &&
          s.finish() == kBadMagic && !m.activations); }
  { Mock m; Session s(m, kT); s.begin(); s.feed(good.data(), 5000); s.abort();
    CHECK(s.error() == kAborted && m.aborts == 1 && s.finish() == kAborted && !m.activations); }
  { Mock m; Session s(m, kT); CHECK(s.feed(good.data(), 10) == kBusy && s.begin() == kBusy); }
  { Mock m; Session s(m, kT); s.begin(); s.feed(good.data(), good.size());
    CHECK(s.finish() == kOk && s.done() && s.finish() == kBusy && m.activations == 1); }
  CHECK(runOn(good) == kOk);
  CHECK(httpStatus(kOk) == 200 && httpStatus(kNoKey) == 501 && httpStatus(kBadSignature) == 403 && httpStatus(kBadSize) == 413);
  // wire compatibility with a package made by ota47_tool.py (structure only; mock cannot verify ECDSA)
  if (argc > 1) {
    std::string dir = argv[1];
    FILE* f = fopen((dir + "/good.ota47").c_str(), "rb");
    CHECK(f != nullptr);
    if (f) {
      Bytes b(100000); size_t n = fread(b.data(), 1, b.size(), f); fclose(f); b.resize(n);
      Header h; CHECK(parseHeader(b.data(), h) == kOk);
      CHECK(h.fwSize == 8192 && h.version == 7 && h.chip == kChipEsp32S3 && h.slotSize == kSlotBytes &&
            h.flashSize == kFlashBytes && !strcmp(h.board, "LCARS47-WS-ESP32S3") && b.size() == kPrefixSize + 8192);
      Sha s; s.start(); s.update(b.data() + kPrefixSize, 8192); uint8_t d[32]; s.finish(d);
      CHECK(!memcmp(d, h.sha, 32));
      Mock m; Session sess(m, Target{"LCARS47-WS-ESP32S3", kChipEsp32S3, kSlotBytes, kFlashBytes, 6});
      sess.begin(); CHECK(sess.feed(b.data(), b.size()) == kBadSignature);  // mock key != real key: must refuse
      CHECK(m.begins == 0 && m.flash.empty());
    }
  }
  printf("%s: %d checks, %d failures\n", fails ? "FAILED" : "PASS", checks, fails);
  return fails ? 1 : 0;
}
