// ============================================================================
// SmartLockAudioPolicy.h — профильные интервалы и громкость тревог (0.5.26)
// Чистые константы/арифметика без ядра и железа: отдельно проверяется host-тестом.
// ============================================================================
#pragma once
#include <stdint.h>

namespace sl_audio_policy {

// Забытая открытая дверь: не сирена, а периодическое голосовое напоминание.
constexpr uint32_t DOOR_REPEAT_MS = 60000UL;

// Взлом: максимальная громкость на 90 с, затем возврат к день/ночь.
// Снятие тревоги не блокируется этим интервалом.
constexpr uint32_t FORCED_BOOST_MS = 90000UL;
constexpr uint8_t  FORCED_BOOST_VOLUME = 30;

// Переутверждение нужно только против штатного applyVolume() AudioService при
// смене день/ночь или настроек во время усиления. Команда volume не делает stop.
constexpr uint32_t FORCED_BOOST_REASSERT_MS = 1000UL;

// 0.5.28: только транспорт через тихие часы. Не запускает LOOP/сирену и не
// меняет громкость; числовое значение соответствует SndPriority::Alarm.
constexpr uint8_t NIGHT_ACCESS_PRIORITY = 3;

inline bool nightAccessAllowed(bool manualQuiet, bool forcedAlarm,
                               bool sirenActive) {
    return !manualQuiet && !forcedAlarm && !sirenActive;
}

// Безопасно и при переполнении millis().
inline bool elapsed(uint32_t nowMs, uint32_t sinceMs, uint32_t intervalMs) {
    return (uint32_t)(nowMs - sinceMs) >= intervalMs;
}

} // namespace sl_audio_policy
