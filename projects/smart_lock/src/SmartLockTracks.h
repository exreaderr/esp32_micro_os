// ============================================================================
// SmartLockTracks.h — КАРТА SD-КАРТЫ DFPLAYER (из монолита v2.5.0, часть 1)
// ============================================================================
// Физическая раскладка звуковых файлов. Семантическая привязка к событиям —
// в SmartLockSoundPack.h (данные ISoundPack); динамический контент (имена
// жильцов, папка 02) играется через AudioService::sayRaw().
//
// SD-карта:
//   /01/001..004.mp3  — приветствия по времени суток;
//   /02/001..099.mp3  — имена жильцов (track = voice_track из базы карт);
//   /03/001..041.mp3  — служебные фразы (enum Action ниже; 031 резерв);
//   /04/099.mp3       — настоящий звук сирены ПАЗ (зацикленный, Alarm);
// Персональная последовательность 0.5.25: /01/приветствие → /02/имя →
// /03/009 «доступ разрешён». Отдельные файлы /11../14 не используются.
//   /ADVERT/001..003  — побайтовые копии аварийных фраз /03, сохранённые на SD
//                       как принятый резерв. Начиная с 0.5.25 профиль их не
//                       вызывает: полевая проверка показала, что команда 0x13
//                       на фактическом клоне из покоя ненадёжна; аварийные
//                       фразы играются напрямую из /03 через playFolder.
// ============================================================================
#pragma once
#include <cstdint>

namespace sl_track {

// --- Папки ------------------------------------------------------------------
constexpr uint8_t FOLDER_TIME   = 1;  // 001 утро / 002 день / 003 вечер / 004 ночь
constexpr uint8_t FOLDER_NAMES  = 2;  // 001–099 — имена жильцов (voice_track)
constexpr uint8_t FOLDER_ACTION = 3;  // служебные фразы (ниже)
constexpr uint8_t SIREN_FOLDER  = 4;  // сирена ПАЗ
constexpr uint8_t SIREN_TRACK   = 99; // /04/099.mp3 — НЕ корневой play(99):
                                      // глобальный индекс на клоне зависит от
                                      // очерёдности записи файлов — ненадёжен!

// --- Папка /ADVERT (резерв 0.5.24; в 0.5.25 SoundPhrase её не использует) ---
enum Advert : uint8_t {
    ADVERT_DOOR_TIMEOUT = 1,
    ADVERT_POWER_LOST   = 2,
    ADVERT_ALARM_FORCED = 3
};

// --- Папка 03: служебные фразы ----------------------------------------------
enum Action : uint8_t {
    MODE_NORMAL      = 1,
    MODE_ACCEPT      = 2,
    MODE_TRIGGER     = 3,
    KEY_ADDED        = 4,
    BEEP             = 5,   // только служебное подтверждение, не «ключ существует»
    KEY_DELETED      = 6,
    BASE_CLEARED     = 7,
    MEMORY_FULL      = 8,
    ACCESS_GRANTED   = 9,
    ACCESS_DENIED    = 10,
    DOOR_TIMEOUT     = 11,
    ALARM_FORCED     = 12,
    SYS_START        = 13,
    NET_OK           = 14,
    NET_ERROR        = 15,
    MQTT_OK          = 16,
    MQTT_ERROR       = 17,
    POWER_LOST       = 18,
    POWER_RESTORED   = 19,
    BATTERY_LOW      = 20,
    OTA_START        = 21,
    OTA_SUCCESS      = 22,
    OTA_FAILED       = 23,
    BLOCKED_BY_ADMIN = 24,
    REMOTE_OPEN      = 25,
    MODE_LOCAL       = 26,
    MODE_NET_ONLY    = 27,
    MODE_NET_MQTT    = 28,
    KEY_EXISTS       = 29,
    KEY_NOT_FOUND    = 30,
    DOOR_OPEN        = 31,  // резерв: не озвучивать каждое открытие двери
    KEY_EXPIRED      = 32,
    EXIT_SCHEDULE_BLOCKED = 33,
    RTC_ERROR        = 34,
    RTC_RESTORED     = 35,
    RELAY_ALARM      = 36,
    DB_RESTORED      = 37,
    DB_ERROR         = 38,
    CONFIG_SAVE_ERROR = 39,
    STORAGE_LOW      = 40,
    EXIT_GRANTED     = 41
};

// Тихий режим (lock.quiet_mode из монолита): пропускаются ТОЛЬКО эти треки.
// Политику применяет SmartLockApp до вызова AudioService (это решение профиля,
// не ядра: у светофора тихий режим может значить другое).
inline bool allowedInQuietMode(uint8_t actionTrack) {
    return actionTrack == DOOR_TIMEOUT || actionTrack == ALARM_FORCED ||
           actionTrack == POWER_LOST || actionTrack == RTC_ERROR ||
           actionTrack == RELAY_ALARM || actionTrack == DB_ERROR;
}

// Приветствие по времени суток (папка 01)
inline uint8_t timeOfDayTrack(uint8_t hour) {
    if (hour >= 6  && hour < 12) return 1;  // Доброе утро
    if (hour >= 12 && hour < 18) return 2;  // Добрый день
    if (hour >= 18 && hour < 23) return 3;  // Добрый вечер
    return 4;                               // Здравствуйте (ночь)
}

} // namespace sl_track
