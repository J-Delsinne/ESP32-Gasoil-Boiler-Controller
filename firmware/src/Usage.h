#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <time.h>

// Verbruik per dag, maand en jaar, afgeleid uit de branderseconden.
// Elke periode onthoudt de tellerstand bij haar begin en het resultaat van de
// vorige periode. Zonder gelijkgezette klok wordt er niet gewisseld van periode.
struct UsagePeriod {
  uint32_t key = 0;       // datum van de lopende periode, 0 = nog niet gestart
  uint32_t startRun = 0;  // branderseconden bij het begin van de periode
  uint32_t prevRun = 0;   // branderseconden van de vorige periode

  uint32_t current(uint32_t total) const { return key != 0 && total > startRun ? total - startRun : 0; }

  bool roll(uint32_t newKey, uint32_t total) {
    if (key == newKey) return false;
    if (key != 0) prevRun = current(total);
    key = newKey;
    startRun = total;
    return true;
  }
};

class Usage {
 public:
  UsagePeriod day, month, year;

  // Geeft true als er een nieuwe dag, maand of jaar begonnen is.
  bool update(uint32_t totalRun) {
    struct tm t;
    if (!getLocalTime(&t, 0)) return false;
    uint32_t y = (uint32_t)t.tm_year + 1900, m = (uint32_t)t.tm_mon + 1;
    bool changed = day.roll(y * 10000 + m * 100 + (uint32_t)t.tm_mday, totalRun);
    changed |= month.roll(y * 100 + m, totalRun);
    changed |= year.roll(y, totalRun);
    return changed;
  }

  void load(Preferences& p) {
    read(p, day, "d");
    read(p, month, "m");
    read(p, year, "y");
  }

  void save(Preferences& p) const {
    write(p, day, "d");
    write(p, month, "m");
    write(p, year, "y");
  }

 private:
  static void read(Preferences& p, UsagePeriod& u, const char* prefix) {
    String k(prefix);
    u.key = p.getULong((k + "k").c_str(), 0);
    u.startRun = p.getULong((k + "s").c_str(), 0);
    u.prevRun = p.getULong((k + "p").c_str(), 0);
  }
  static void write(Preferences& p, const UsagePeriod& u, const char* prefix) {
    String k(prefix);
    p.putULong((k + "k").c_str(), u.key);
    p.putULong((k + "s").c_str(), u.startRun);
    p.putULong((k + "p").c_str(), u.prevRun);
  }
};
