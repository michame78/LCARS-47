// LCARS 47 offline-signed OTA: platform independent core (host testable) +
// small device API. Package format and procedure: ota_tools/README.md.
//
// Package = header(128) | signature(64) | firmware image. Everything the device
// needs to decide (board, chip, flash, slot, size, version, SHA-256 of the image)
// is inside the 128 B header, which is covered by an ECDSA P-256 signature.
// The signature is checked BEFORE the first byte is written to the inactive slot;
// the SHA-256 of the image is checked BEFORE the slot is activated.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ota47 {

constexpr char kMagic[8] = {'L', 'C', '4', '7', 'O', 'T', 'A', '1'};
constexpr size_t kHeaderSize = 128;
constexpr size_t kSigSize = 64;  // raw r||s, big endian
constexpr size_t kPrefixSize = 192;  // kHeaderSize + kSigSize
constexpr size_t kBoardSize = 32;
constexpr size_t kHashSize = 32;
constexpr size_t kImageProbe = 16;  // image bytes inspected before first write
constexpr uint16_t kFormat = 1;
constexpr uint16_t kChipEsp32S3 = 9;
constexpr uint32_t kMinImage = 4096;
constexpr uint32_t kSlotBytes = 0x300000;  // app0/app1 3 MiB (app3M_fat9M_16MB)
constexpr uint32_t kFlashBytes = 0x1000000;  // 16 MiB

// Header field offsets (little endian), mirrored in ota_tools/ota47_tool.py.
constexpr size_t kOffMagic = 0;
constexpr size_t kOffFormat = 8;
constexpr size_t kOffHeaderSize = 10;
constexpr size_t kOffChip = 12;
constexpr size_t kOffFlags = 14;
constexpr size_t kOffFwSize = 16;
constexpr size_t kOffVersion = 20;
constexpr size_t kOffSlot = 24;
constexpr size_t kOffFlash = 28;
constexpr size_t kOffBoard = 32;
constexpr size_t kOffSha = 64;
constexpr size_t kOffReserved = 96;

// Concrete return codes. Numbers are part of the HTTP reply ("OTA <n> <NAME>").
enum Result : int {
  kOk = 0,
  kNoKey = 1,          // no/invalid public key compiled in: fail closed
  kNotAllowed = 2,     // service AP not open / window expired / bad header
  kBusy = 3,
  kBadMagic = 10,
  kBadHeader = 11,     // format, header size, flags or reserved bytes
  kBadSignature = 12,
  kBoardMismatch = 13, // board id, chip, flash size or slot size
  kBadSize = 14,       // 0, < kMinImage or > slot
  kOldVersion = 15,    // version <= running version
  kTruncated = 20,
  kTrailing = 21,
  kBadHash = 22,
  kBadImage = 23,      // image header / chip id / app descriptor / esp_ota_end
  kNoFile = 24,
  kAborted = 25,
  kNoSlot = 30,
  kFlash = 31,
  kActivate = 32,
};

inline const char* name(Result r) {
  switch (r) {
    case kOk: return "OK";
    case kNoKey: return "NO_KEY";
    case kNotAllowed: return "NOT_ALLOWED";
    case kBusy: return "BUSY";
    case kBadMagic: return "BAD_MAGIC";
    case kBadHeader: return "BAD_HEADER";
    case kBadSignature: return "BAD_SIGNATURE";
    case kBoardMismatch: return "BOARD_MISMATCH";
    case kBadSize: return "BAD_SIZE";
    case kOldVersion: return "OLD_VERSION";
    case kTruncated: return "TRUNCATED";
    case kTrailing: return "TRAILING";
    case kBadHash: return "BAD_HASH";
    case kBadImage: return "BAD_IMAGE";
    case kNoFile: return "NO_FILE";
    case kAborted: return "ABORTED";
    case kNoSlot: return "NO_SLOT";
    case kFlash: return "FLASH_ERROR";
    case kActivate: return "ACTIVATE_ERROR";
  }
  return "UNKNOWN";
}

inline int httpStatus(Result r) {
  switch (r) {
    case kOk: return 200;
    case kNoKey: return 501;
    case kNotAllowed: return 403;
    case kBusy: return 409;
    case kBadSignature: return 403;
    case kBoardMismatch: return 422;
    case kBadSize: return 413;
    case kOldVersion: return 409;
    case kBadHash: return 422;
    case kBadImage: return 422;
    case kNoSlot: return 500;
    case kFlash: return 500;
    case kActivate: return 500;
    default: return 400;
  }
}

struct Header {
  uint16_t chip;
  uint32_t fwSize, version, slotSize, flashSize;
  char board[kBoardSize];
  uint8_t sha[kHashSize];
};

inline uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

// Structural parse only (NO signature check): used by Session and by tests.
inline Result parseHeader(const uint8_t* h, Header& out) {
  if (memcmp(h + kOffMagic, kMagic, sizeof(kMagic))) return kBadMagic;
  if (rd16(h + kOffFormat) != kFormat || rd16(h + kOffHeaderSize) != kHeaderSize ||
      rd16(h + kOffFlags) != 0)
    return kBadHeader;
  for (size_t i = kOffReserved; i < kHeaderSize; i++)
    if (h[i]) return kBadHeader;
  const uint8_t* b = h + kOffBoard;
  size_t len = 0;
  while (len < kBoardSize && b[len]) len++;
  if (len == 0 || len == kBoardSize) return kBadHeader;  // needs NUL terminator
  for (size_t i = len; i < kBoardSize; i++)
    if (b[i]) return kBadHeader;
  out.chip = rd16(h + kOffChip);
  out.fwSize = rd32(h + kOffFwSize);
  out.version = rd32(h + kOffVersion);
  out.slotSize = rd32(h + kOffSlot);
  out.flashSize = rd32(h + kOffFlash);
  memcpy(out.board, b, kBoardSize);
  memcpy(out.sha, h + kOffSha, kHashSize);
  return kOk;
}

// What this device is. slotSize/flashSize are compared with the signed header.
struct Target {
  const char* board;
  uint16_t chip;
  uint32_t slotSize, flashSize, runningVersion;
};

// Hooks implemented by the firmware (Ota47.cpp) or by the host test mock.
class Platform {
 public:
  virtual ~Platform() {}
  virtual bool keyPresent() = 0;  // false => every update is refused
  virtual bool verify(const uint8_t digest[32], const uint8_t sig[64]) = 0;
  virtual void shaStart() = 0;
  virtual void shaUpdate(const uint8_t* d, size_t n) = 0;
  virtual void shaFinish(uint8_t out[32]) = 0;
  virtual uint32_t slotBytes() = 0;       // size of the INACTIVE slot, 0 = none
  virtual Result slotBegin() = 0;         // kOk / kNoSlot / kFlash
  virtual bool slotWrite(const uint8_t* d, size_t n) = 0;
  virtual Result slotEnd() = 0;           // kOk / kBadImage / kFlash
  virtual bool slotActivate() = 0;
  virtual void slotAbort() = 0;
};

// One upload: begin() -> feed()* -> finish(). Errors are sticky; any error after
// the slot was opened aborts it. The slot is activated only inside finish().
class Session {
 public:
  Session(Platform& p, const Target& t) : p_(p), t_(t) {}

  Result begin() {
    if (state_ != kIdle) return fail(kBusy);
    if (!p_.keyPresent()) return fail(kNoKey);
    if (p_.slotBytes() != t_.slotSize) return fail(kNoSlot);
    state_ = kHeader;
    return kOk;
  }

  Result feed(const uint8_t* d, size_t n) {
    if (state_ == kFailed) return err_;
    if (state_ != kHeader && state_ != kBody) return fail(kBusy);
    while (n) {
      if (state_ == kHeader) {
        size_t take = kPrefixSize - have_;
        if (take > n) take = n;
        memcpy(buf_ + have_, d, take);
        have_ += take;
        d += take;
        n -= take;
        if (have_ == kPrefixSize) {
          Result r = checkHeader();
          if (r != kOk) return fail(r);
          state_ = kBody;
        }
        continue;
      }
      if (n > fwSize_ - got_) return fail(kTrailing);
      if (got_ < kImageProbe) {  // hold the first bytes until they are checked
        size_t k = kImageProbe - got_;
        if (k > n) k = n;
        memcpy(probe_ + got_, d, k);
        got_ += k;
        d += k;
        n -= k;
        if (got_ == kImageProbe) {
          Result r = checkImage();
          if (r != kOk) return fail(r);
          r = p_.slotBegin();
          if (r != kOk) return fail(r);
          open_ = true;
          p_.shaUpdate(probe_, kImageProbe);
          if (!p_.slotWrite(probe_, kImageProbe)) return fail(kFlash);
        }
        continue;
      }
      p_.shaUpdate(d, n);
      if (!p_.slotWrite(d, n)) return fail(kFlash);
      got_ += uint32_t(n);
      n = 0;
    }
    return kOk;
  }

  Result finish() {
    if (state_ == kFailed) return err_;
    if (state_ == kIdle || state_ == kDone) return fail(kBusy);
    if (state_ == kHeader) return fail(have_ == 0 ? kNoFile : kTruncated);
    if (got_ != fwSize_) return fail(kTruncated);
    uint8_t sum[kHashSize];
    p_.shaFinish(sum);
    uint8_t diff = 0;
    for (size_t i = 0; i < kHashSize; i++) diff |= uint8_t(sum[i] ^ hdr_.sha[i]);
    if (diff) return fail(kBadHash);
    Result r = p_.slotEnd();
    open_ = false;
    if (r != kOk) return fail(r);
    if (!p_.slotActivate()) return fail(kActivate);
    state_ = kDone;
    return kOk;
  }

  void abort() {
    if (state_ != kDone && state_ != kFailed) fail(kAborted);
  }
  bool done() const { return state_ == kDone; }
  Result error() const { return state_ == kFailed ? err_ : kOk; }

 private:
  enum State { kIdle, kHeader, kBody, kDone, kFailed };

  Result fail(Result r) {
    if (open_) p_.slotAbort();
    open_ = false;
    if (state_ != kFailed) err_ = r;
    state_ = kFailed;
    return err_;
  }

  Result checkHeader() {
    Result r = parseHeader(buf_, hdr_);
    if (r != kOk) return r;
    uint8_t digest[kHashSize];
    p_.shaStart();
    p_.shaUpdate(buf_, kHeaderSize);
    p_.shaFinish(digest);
    if (!p_.verify(digest, buf_ + kHeaderSize)) return kBadSignature;
    // Header is authentic from here on.
    if (hdr_.chip != t_.chip || hdr_.slotSize != t_.slotSize ||
        hdr_.flashSize != t_.flashSize || strcmp(hdr_.board, t_.board))
      return kBoardMismatch;
    if (hdr_.fwSize < kMinImage || hdr_.fwSize > t_.slotSize) return kBadSize;
    if (hdr_.version <= t_.runningVersion) return kOldVersion;
    fwSize_ = hdr_.fwSize;
    got_ = 0;
    p_.shaStart();
    return kOk;
  }

  Result checkImage() const {
    // esp_image_header_t: magic 0xE9, segment count, chip id at offset 12.
    if (probe_[0] != 0xE9 || probe_[1] == 0 || probe_[1] > 16) return kBadImage;
    if (rd16(probe_ + 12) != t_.chip) return kBadImage;
    return kOk;
  }

  Platform& p_;
  Target t_;
  State state_ = kIdle;
  Result err_ = kOk;
  bool open_ = false;
  size_t have_ = 0;
  uint32_t fwSize_ = 0, got_ = 0;
  Header hdr_ = {};
  uint8_t buf_[kPrefixSize] = {};
  uint8_t probe_[kImageProbe] = {};
};

}  // namespace ota47

#ifdef ARDUINO
class WebServer;
// Registers POST /ota (multipart field "fw"). `allowed` must be true only while
// the manually opened service AP window is open and the request is authorised.
// Without OtaPublic.h (public key) every upload is refused with 501 NO_KEY.
void ota47Attach(WebServer& server, bool (*allowed)());
// True if a valid public key is compiled in.
bool ota47Armed();
void ota47ResetRequest();
#endif
