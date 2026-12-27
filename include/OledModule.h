#pragma once
#include "OledScreens.h"

namespace oled {
// Called from loopTask. The display worker owns Wire until standby().
bool begin(int buttonPin);
// False until the previous screen has been visible for two seconds.
// A real button edge permits the next change immediately. Progress updates
// on the same screen never wait and never restart the timer.
bool tryShow(Screen screen, uint32_t elapsedMs = 0, uint32_t totalMs = 0);
// Timed from the first completed display transfer. No display means no hold.
bool visibleFor(uint32_t durationMs);
void buttonPressed();
// Leave the powered controller displaying the final frame through deep sleep.
void standby(bool mail, uint8_t position);
} // namespace oled
