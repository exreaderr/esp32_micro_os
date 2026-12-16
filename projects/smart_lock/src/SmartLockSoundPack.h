// ============================================================================
// SmartLockSoundPack.h — ЗВУКОВОЕ НАПОЛНЕНИЕ СКУД (ISoundPack, чистые данные)
// ============================================================================
// Привязка семантических имён к раскладке SD (SmartLockTracks.h). Кода нет:
// смена озвучки/языка = другой SoundPack, прошивка не меняется.
//
// Динамический контент (имя жильца, папка 02) в таблице отсутствует
// намеренно: трек зависит от записи в базе карт и играется через
// AudioService::sayRaw(FOLDER_NAMES, user->track, ...) после приветствия.
// ============================================================================
#pragma once

#include <services/ISoundPack.h>
#include "SmartLockTracks.h"

class SmartLockSoundPack : public ISoundPack {
public:
    // 0.5.26: дверное напоминание проходит тихие часы, но остаётся голосом,
    // а не LOOP-сиреной. Взлом должен прерывать даже его: очередь ядра
    // сравнивает uint8_t строго по величине, отдельного изменения ядра не нужно.
    static constexpr uint8_t DOOR_WARNING_PRIORITY =
        (uint8_t)SndPriority::Alarm;
    static constexpr uint8_t FORCED_ENTRY_PRIORITY =
        DOOR_WARNING_PRIORITY + 1;

    const char* packName() const override { return "smart_lock_ru_v2"; }

    const SoundPhrase* phrases(uint8_t& count) const override {
        using P = SndPriority;
        static const SoundPhrase TABLE[] = {
            // --- Слоты ядра (ядро озвучивает системные события само) ------
            { "sys.boot",          sl_track::FOLDER_ACTION, sl_track::SYS_START,
              (uint8_t)P::Normal,    0 },
            { "sys.alarm",         sl_track::SIREN_FOLDER,  sl_track::SIREN_TRACK,
              (uint8_t)P::Alarm,     SND_FLAG_LOOP },

            // --- Режимы СКУД ------------------------------------------------
            { "sl.mode.normal",    3, sl_track::MODE_NORMAL,  (uint8_t)P::Normal, 0 },
            { "sl.mode.accept",    3, sl_track::MODE_ACCEPT,  (uint8_t)P::Normal, 0 },
            { "sl.mode.trigger",   3, sl_track::MODE_TRIGGER, (uint8_t)P::Normal, 0 },

            // --- База карт ----------------------------------------------------
            { "sl.key.added",      3, sl_track::KEY_ADDED,    (uint8_t)P::Normal, 0 },
            { "sl.key.exists",     3, sl_track::KEY_EXISTS,   (uint8_t)P::Normal, 0 },
            { "sl.key.deleted",    3, sl_track::KEY_DELETED,  (uint8_t)P::Normal, 0 },
            { "sl.base.cleared",   3, sl_track::BASE_CLEARED, (uint8_t)P::Important, 0 },
            { "sl.memory.full",    3, sl_track::MEMORY_FULL,  (uint8_t)P::Important, 0 },
            { "sl.key.not_found",  3, sl_track::KEY_NOT_FOUND, (uint8_t)P::Normal, 0 },
            { "sl.key.expired",    3, sl_track::KEY_EXPIRED,  (uint8_t)P::Normal, 0 },
            { "sl.db.restored",    3, sl_track::DB_RESTORED,  (uint8_t)P::Important, 0 },
            { "sl.db.error",       3, sl_track::DB_ERROR,     (uint8_t)P::Important, 0 },

            // --- Доступ ---------------------------------------------------------
            // Вердикт разрешённого прохода — третий элемент greeting-first.
            // Тот же Ambient, что у /01 и /02: FIFO без stop/preempt внутри цепочки.
            { "sl.access.granted", 3, sl_track::ACCESS_GRANTED, (uint8_t)P::Ambient, 0 },
            { "sl.access.denied",  3, sl_track::ACCESS_DENIED,  (uint8_t)P::Normal, 0 },
            { "sl.blocked.admin",  3, sl_track::BLOCKED_BY_ADMIN, (uint8_t)P::Normal, 0 },
            { "sl.exit.schedule",  3, sl_track::EXIT_SCHEDULE_BLOCKED, (uint8_t)P::Normal, 0 },
            { "sl.exit.granted",   3, sl_track::EXIT_GRANTED,   (uint8_t)P::Normal, 0 },
            { "sl.remote.open",    3, sl_track::REMOTE_OPEN,    (uint8_t)P::Normal, 0 },
            { "sl.beep",           3, sl_track::BEEP,           (uint8_t)P::Ambient, 0 },

            // --- Приветствия (цепочка: время суток -> имя -> доступ разрешён) --
            { "sl.greet.morning",  1, 1, (uint8_t)P::Ambient, 0 },
            { "sl.greet.day",      1, 2, (uint8_t)P::Ambient, 0 },
            { "sl.greet.evening",  1, 3, (uint8_t)P::Ambient, 0 },
            { "sl.greet.night",    1, 4, (uint8_t)P::Ambient, 0 },

            // --- Сеть/система (штатные) ------------------------------------------
            { "sl.net.ok",         3, sl_track::NET_OK,     (uint8_t)P::Ambient, 0 },
            { "sl.net.error",      3, sl_track::NET_ERROR,  (uint8_t)P::Important, 0 },
            { "sl.mqtt.ok",        3, sl_track::MQTT_OK,    (uint8_t)P::Ambient, 0 },
            { "sl.mqtt.error",     3, sl_track::MQTT_ERROR, (uint8_t)P::Normal, 0 },
            { "sl.power.restored", 3, sl_track::POWER_RESTORED, (uint8_t)P::Ambient, 0 },
            { "sl.ota.start",      3, sl_track::OTA_START,   (uint8_t)P::Ambient, 0 },
            { "sl.ota.success",    3, sl_track::OTA_SUCCESS, (uint8_t)P::Normal, 0 },
            { "sl.ota.failed",     3, sl_track::OTA_FAILED,  (uint8_t)P::Important, 0 },
            { "sl.rtc.error",      3, sl_track::RTC_ERROR,   (uint8_t)P::Important, 0 },
            { "sl.rtc.restored",   3, sl_track::RTC_RESTORED, (uint8_t)P::Ambient, 0 },
            { "sl.relay.alarm",    3, sl_track::RELAY_ALARM, (uint8_t)P::Alarm, 0 },
            { "sl.config.save_error", 3, sl_track::CONFIG_SAVE_ERROR, (uint8_t)P::Important, 0 },
            { "sl.storage.low",    3, sl_track::STORAGE_LOW, (uint8_t)P::Normal, 0 },

            // --- Аварийные: надёжный playFolder на фактическом клоне ------------
            // Полевой отказ 0.5.24: команда 0x13 из покоя не давала ни фразы,
            // ни смены состояния драйвера. Играем принятые исходники из /03;
            // /ADVERT на SD сохраняется, но профиль больше не зависит от 0x13.
            // Дверь: Alarm только как транспортный приоритет против молчания
            // тихих часов; громкость остаётся дневной/ночной, LOOP отсутствует.
            { "sl.door.timeout",   3, sl_track::DOOR_TIMEOUT,
              DOOR_WARNING_PRIORITY, 0 },
            { "sl.power.lost",     3, sl_track::POWER_LOST,
              (uint8_t)P::Important, 0 },
            // Взлом строго выше дверного напоминания: preempt до голоса, затем
            // обычная Alarm-LOOP сирена ждёт FINISHED голосовой фразы.
            { "sl.alarm.forced",   3, sl_track::ALARM_FORCED,
              FORCED_ENTRY_PRIORITY, 0 },
        };
        count = sizeof(TABLE) / sizeof(TABLE[0]);
        return TABLE;
    }
};
