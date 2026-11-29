#include "xbox_report.h"

namespace robot {
namespace {

inline uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

uint32_t hatBits(uint8_t hat) {
  switch (hat) {
    case 1: return kPadUp;
    case 2: return kPadUp | kPadRight;
    case 3: return kPadRight;
    case 4: return kPadDown | kPadRight;
    case 5: return kPadDown;
    case 6: return kPadDown | kPadLeft;
    case 7: return kPadLeft;
    case 8: return kPadUp | kPadLeft;
    default: return 0;  // 0 = centred (anything else is treated as centred too)
  }
}

}  // namespace

bool parseXboxMain(const uint8_t* d, size_t len, GamepadState& out) {
  if (!d) return false;
  if (len == kXboxMainReportLen + 1 && d[0] == 0x01) {  // report id included
    d++;
    len--;
  }
  if (len < kXboxMainReportLen || len > kXboxMainReportLen + 1) return false;
  GamepadState s;
  s.connected = true;
  s.lx = normAxis(u16(d + 0), 0, 65535);
  s.ly = -normAxis(u16(d + 2), 0, 65535);  // the report says 0 = up; we use + = up
  s.rx = normAxis(u16(d + 4), 0, 65535);
  s.ry = -normAxis(u16(d + 6), 0, 65535);
  s.lt = normTrigger(u16(d + 8) & 0x3FF, 1023);
  s.rt = normTrigger(u16(d + 10) & 0x3FF, 1023);
  uint32_t b = hatBits(d[12] & 0x0F);
  uint8_t m = d[13], c = d[14];
  if (m & 0x01) b |= kPadA;
  if (m & 0x02) b |= kPadB;
  if (m & 0x08) b |= kPadX;
  if (m & 0x10) b |= kPadY;
  if (m & 0x40) b |= kPadLB;
  if (m & 0x80) b |= kPadRB;
  if (c & 0x04) b |= kPadView;
  if (c & 0x08) b |= kPadMenu;
  if (c & 0x10) b |= kPadXbox;
  if (c & 0x20) b |= kPadLS;
  if (c & 0x40) b |= kPadRS;
  if (len > 15 && (d[15] & 0x01)) b |= kPadShare;
  s.buttons = b;
  out = s;
  return true;
}

bool XboxDecoder::feed(uint8_t reportId, const uint8_t* data, size_t len, GamepadState& out) {
  bool isMain = reportId == 1 || (reportId == 0 && len >= kXboxMainReportLen);
  if (isMain) {
    GamepadState s;
    if (!parseXboxMain(data, len, s)) return false;
    mainReports_++;
    last_ = s;
    haveMain_ = true;
  } else if (reportId == 2 || (reportId == 0 && len == 1)) {  // 1708: Xbox button (AC Home)
    otherReports_++;
    if (!data || len < 1) return false;
    home_ = data[0] & 0x01;
    if (!haveMain_) return false;
  } else {
    otherReports_++;  // battery / other reports: ignored here
    return false;
  }
  out = last_;
  if (home_) out.buttons |= kPadXbox;
  return true;
}

}  // namespace robot
