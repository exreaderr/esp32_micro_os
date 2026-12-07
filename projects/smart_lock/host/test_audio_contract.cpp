// Host-проверка звукового контракта smart_lock 0.5.24.
// Компилируются реальные профильные SmartLockSoundPack.h и SmartLockTracks.h.
#include <cstring>
#include <iostream>
#include "SmartLockSoundPack.h"

namespace {
int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void expectPhrase(SmartLockSoundPack& pack, const char* name,
                  uint8_t folder, uint8_t track) {
    const SoundPhrase* phrase = pack.find(name);
    expect(phrase != nullptr, name);
    if (phrase != nullptr) {
        expect(phrase->folder == folder && phrase->track == track,
               "phrase folder/track mismatch");
    }
}
}

int main() {
    static_assert(sl_track::FOLDER_TIME == 1 && sl_track::FOLDER_NAMES == 2,
                  "greeting-first must keep separate /01 and /02 files");
    static_assert(sl_track::BEEP == 5 && sl_track::KEY_EXISTS == 29,
                  "beep and existing-key phrase must be different tracks");
    static_assert(sl_track::SIREN_FOLDER == 4 && sl_track::SIREN_TRACK == 99,
                  "siren must remain /04/099.mp3");

    SmartLockSoundPack pack;
    expect(std::strcmp(pack.packName(), "smart_lock_ru_v2") == 0,
           "sound pack version");

    uint8_t count = 0;
    const SoundPhrase* table = pack.phrases(count);
    expect(table != nullptr && count > 0, "non-empty phrase table");
    for (uint8_t i = 0; i < count; ++i) {
        expect(table[i].name != nullptr && table[i].name[0] != '\0',
               "phrase has a name");
        for (uint8_t j = (uint8_t)(i + 1); j < count; ++j) {
            expect(std::strcmp(table[i].name, table[j].name) != 0,
                   "semantic names are unique");
        }
    }

    expect(pack.find("sl.greeting.pause") == nullptr,
           "separate greeting pause is removed");
    expect(count == 41, "phrase table contains 41 entries");

    expectPhrase(pack, "sl.beep", 3, sl_track::BEEP);
    expectPhrase(pack, "sl.key.exists", 3, sl_track::KEY_EXISTS);
    expectPhrase(pack, "sl.key.not_found", 3, sl_track::KEY_NOT_FOUND);
    expectPhrase(pack, "sl.key.expired", 3, sl_track::KEY_EXPIRED);
    expectPhrase(pack, "sl.blocked.admin", 3, sl_track::BLOCKED_BY_ADMIN);
    expectPhrase(pack, "sl.exit.schedule", 3, sl_track::EXIT_SCHEDULE_BLOCKED);
    expectPhrase(pack, "sl.exit.granted", 3, sl_track::EXIT_GRANTED);
    expectPhrase(pack, "sl.net.error", 3, sl_track::NET_ERROR);
    expectPhrase(pack, "sl.mqtt.error", 3, sl_track::MQTT_ERROR);
    expectPhrase(pack, "sl.rtc.error", 3, sl_track::RTC_ERROR);
    expectPhrase(pack, "sl.rtc.restored", 3, sl_track::RTC_RESTORED);
    expectPhrase(pack, "sl.relay.alarm", 3, sl_track::RELAY_ALARM);
    expectPhrase(pack, "sl.db.restored", 3, sl_track::DB_RESTORED);
    expectPhrase(pack, "sl.db.error", 3, sl_track::DB_ERROR);
    expectPhrase(pack, "sl.config.save_error", 3, sl_track::CONFIG_SAVE_ERROR);
    expectPhrase(pack, "sl.storage.low", 3, sl_track::STORAGE_LOW);
    expect(pack.find("sys.safe_mode") == nullptr,
           "safe mode intentionally remains silent");
    expect(pack.find("sl.door.open") == nullptr,
           "every physical door opening is not announced");

    const SoundPhrase* siren = pack.find("sys.alarm");
    expect(siren != nullptr, "alarm siren is registered");
    if (siren) {
        expect(siren->folder == 4 && siren->track == 99,
               "siren points to /04/099.mp3");
        expect((siren->flags & SND_FLAG_LOOP) != 0,
               "siren keeps loop semantics");
        expect(siren->priority == (uint8_t)SndPriority::Alarm,
               "siren keeps alarm priority");
    }

    expect(sl_track::timeOfDayTrack(0) == 4 &&
           sl_track::timeOfDayTrack(5) == 4 &&
           sl_track::timeOfDayTrack(6) == 1 &&
           sl_track::timeOfDayTrack(11) == 1 &&
           sl_track::timeOfDayTrack(12) == 2 &&
           sl_track::timeOfDayTrack(17) == 2 &&
           sl_track::timeOfDayTrack(18) == 3 &&
           sl_track::timeOfDayTrack(22) == 3 &&
           sl_track::timeOfDayTrack(23) == 4,
           "time-of-day boundaries are unchanged");
    static const char* GREET[4] = {
        "sl.greet.morning", "sl.greet.day", "sl.greet.evening", "sl.greet.night"
    };
    for (uint8_t i = 0; i < 4; ++i) {
        const SoundPhrase* phrase = pack.find(GREET[i]);
        expect(phrase != nullptr, "time-of-day greeting is registered");
        if (phrase) {
            expect(phrase->folder == sl_track::FOLDER_TIME &&
                   phrase->track == (uint8_t)(i + 1),
                   "greeting keeps its separate /01 track");
            expect(phrase->priority == (uint8_t)SndPriority::Ambient,
                   "greeting keeps ambient priority");
        }
    }
    expect(sl_track::allowedInQuietMode(sl_track::DOOR_TIMEOUT) &&
           sl_track::allowedInQuietMode(sl_track::ALARM_FORCED) &&
           sl_track::allowedInQuietMode(sl_track::POWER_LOST) &&
           sl_track::allowedInQuietMode(sl_track::RTC_ERROR) &&
           sl_track::allowedInQuietMode(sl_track::RELAY_ALARM) &&
           sl_track::allowedInQuietMode(sl_track::DB_ERROR) &&
           !sl_track::allowedInQuietMode(sl_track::ACCESS_GRANTED) &&
           !sl_track::allowedInQuietMode(sl_track::EXIT_GRANTED) &&
           !sl_track::allowedInQuietMode(sl_track::NET_ERROR),
           "quiet mode keeps critical alarms and filters routine messages");

    if (failures != 0) {
        std::cerr << "Audio contract: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "Audio contract: PASS; phrases=" << (unsigned)count << '\n';
    return 0;
}
