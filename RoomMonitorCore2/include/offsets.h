// Saves temperature offsets in the Core2's flash, so they survive power loss
// and normal uploads. A room with nothing saved uses its value from config.h.
#pragma once
#include <Preferences.h>

#include "rooms.h"

namespace offsets {

inline Preferences& store() {
  static Preferences p;
  return p;
}

inline void key(char* out, size_t size, int room) {
  snprintf(out, size, "offset%d", room);
}

// Call once at startup.
inline void load(Room* rooms) {
  if (!store().begin("roommonitor", false)) Serial.println("Can't open saved offsets");
  for (int i = 0; i < ROOM_COUNT; i++) {
    char k[12];
    key(k, sizeof(k), i);
    int tenths = store().getShort(k, defaultOffset(i));
    if (abs(tenths) > OFFSET_LIMIT) tenths = defaultOffset(i);
    setOffset(rooms[i], tenths);
  }
}

// Going back to the config.h value removes the saved one, so later edits to
// config.h apply again. Returns false if the flash write failed.
inline bool save(int room, int tenths) {
  char k[12];
  key(k, sizeof(k), room);
  if (tenths == defaultOffset(room)) return !store().isKey(k) || store().remove(k);
  return store().putShort(k, (int16_t)tenths) == sizeof(int16_t);
}

}  // namespace offsets
