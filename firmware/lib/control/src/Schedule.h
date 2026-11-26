#pragma once
#include "Types.h"

namespace control {

// Eén tijdsblok. daysMask: bit 0 = maandag ... bit 6 = zondag.
// Een blok mag over middernacht lopen (endMin < startMin).
struct TimeBlock {
  uint8_t daysMask;
  uint16_t startMin;
  uint16_t endMin;
};

struct WeekSchedule {
  static const uint8_t kMaxBlocks = 8;
  TimeBlock blocks[kMaxBlocks];
  uint8_t count = 0;

  bool add(uint8_t daysMask, uint16_t startMin, uint16_t endMin) {
    if (count >= kMaxBlocks) return false;
    blocks[count++] = TimeBlock{daysMask, startMin, endMin};
    return true;
  }

  // dayOfWeek: 0 = maandag ... 6 = zondag. Een leeg schema is altijd actief.
  bool isActive(uint8_t dayOfWeek, uint16_t minuteOfDay) const {
    if (count == 0) return true;
    uint8_t today = (uint8_t)(1u << (dayOfWeek % 7));
    uint8_t yesterday = (uint8_t)(1u << ((dayOfWeek + 6) % 7));
    for (uint8_t i = 0; i < count; i++) {
      const TimeBlock& b = blocks[i];
      if (b.startMin <= b.endMin) {
        if ((b.daysMask & today) && minuteOfDay >= b.startMin && minuteOfDay < b.endMin) return true;
      } else {
        if ((b.daysMask & today) && minuteOfDay >= b.startMin) return true;
        if ((b.daysMask & yesterday) && minuteOfDay < b.endMin) return true;
      }
    }
    return false;
  }
};

}  // namespace control
