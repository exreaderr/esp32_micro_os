// ============================================================================
// WgL2Telemetry.h — ВОЗРАСТ ПОСЛЕДНЕГО УСПЕШНОГО OPEN-METEO L2 (0.9.11)
// ----------------------------------------------------------------------------
// Профильный retained-топик <prefix>/<id>/telemetry/l2, не ядерный snapshot.
// До первого успеха age_s=null (не ноль): HA обязан показать unknown.
// После успеха возраст вычисляется только по монотонному millis(), поэтому
// NTP/RTC на него не влияют, а беззнаковая разность корректна при wraparound.
// Чистая логика, host-тестируемая. Ядро и конфиг не меняются.
// ============================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>

namespace wgl2 {

inline uint32_t ageSeconds(uint32_t nowMs, uint32_t fetchedMs) {
    return (nowMs - fetchedMs) / 1000UL;
}

inline size_t telemetryJson(uint32_t nowMs, uint32_t fetchedMs,
                            char* buf, size_t cap) {
    if (buf == nullptr || cap == 0) return 0;
    int n;
    if (fetchedMs == 0) {
        n = snprintf(buf, cap, "{\"age_s\":null}");
    } else {
        n = snprintf(buf, cap, "{\"age_s\":%lu}",
                     (unsigned long)ageSeconds(nowMs, fetchedMs));
    }
    return (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
}

} // namespace wgl2
