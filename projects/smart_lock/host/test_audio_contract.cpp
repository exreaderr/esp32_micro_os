// Host-проверка звукового контракта smart_lock 0.5.32.
// 0.5.32 меняет только boot-gate GPIO35; звук, OTA и ночной автомат неизменны.
// Компилируются реальные профильные SoundPack/Tracks/AudioPolicy.
#include <cstring>
#include <iostream>
#include "SmartLockSoundPack.h"
#include "SmartLockAudioPolicy.h"
#include "SmartLockOtaVoicePolicy.h"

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

    const SoundPhrase* granted = pack.find("sl.access.granted");
    expect(granted != nullptr, "access-granted verdict is registered");
    if (granted) {
        expect(granted->priority == (uint8_t)SndPriority::Ambient,
               "greeting, name and verdict share FIFO ambient priority");
    }

    // 0.5.25 field fix: фактический клон не использует 0x13 для этих фраз.
    // Прямые /03-адреса обеспечивают Starting -> Playing -> FINISHED.
    static const struct { const char* name; uint8_t track; uint8_t priority; }
        DIRECT_ALARMS[] = {
            { "sl.door.timeout", sl_track::DOOR_TIMEOUT,
              SmartLockSoundPack::DOOR_WARNING_PRIORITY },
            { "sl.power.lost", sl_track::POWER_LOST,
              (uint8_t)SndPriority::Important },
            { "sl.alarm.forced", sl_track::ALARM_FORCED,
              SmartLockSoundPack::FORCED_ENTRY_PRIORITY }
        };
    for (const auto& expected : DIRECT_ALARMS) {
        const SoundPhrase* phrase = pack.find(expected.name);
        expect(phrase != nullptr, expected.name);
        if (phrase) {
            expect(phrase->folder == sl_track::FOLDER_ACTION &&
                   phrase->track == expected.track,
                   "alarm uses its accepted /03 source track");
            expect(phrase->priority == expected.priority,
                   "alarm keeps its priority");
            expect((phrase->flags & SND_FLAG_ADVERT) == 0,
                   "clone-independent alarm does not use hardware ADVERT");
        }
    }

    // 0.5.26: дверь проходит тихие часы, но взлом всегда её прерывает;
    // LOOP-сирена не вытесняет голос взлома и ждёт его FINISHED.
    const SoundPhrase* door = pack.find("sl.door.timeout");
    const SoundPhrase* forced = pack.find("sl.alarm.forced");
    expect(forced && forced->priority == SmartLockSoundPack::FORCED_ENTRY_PRIORITY,
           "forced voice keeps its dedicated security priority");
    expect(door && (door->flags & SND_FLAG_LOOP) == 0,
           "door reminder never becomes a siren loop");
    expect(SmartLockSoundPack::DOOR_WARNING_PRIORITY >=
           (uint8_t)SndPriority::Alarm,
           "door reminder bypasses quiet-hours dropping");
    expect(SmartLockSoundPack::FORCED_ENTRY_PRIORITY >
           SmartLockSoundPack::DOOR_WARNING_PRIORITY,
           "forced entry outranks door reminder");
    expect(snd::shouldPreempt(SmartLockSoundPack::FORCED_ENTRY_PRIORITY,
                              SmartLockSoundPack::DOOR_WARNING_PRIORITY),
           "forced voice preempts door reminder");
    expect(siren && !snd::shouldPreempt(
           siren->priority, SmartLockSoundPack::FORCED_ENTRY_PRIORITY),
           "siren waits for forced voice instead of preempting it");

    static_assert(sl_audio_policy::DOOR_REPEAT_MS == 60000UL,
                  "door reminder interval must be 60 seconds");
    static_assert(sl_audio_policy::FORCED_BOOST_MS == 90000UL,
                  "forced-entry maximum volume must last 90 seconds");
    static_assert(sl_audio_policy::FORCED_BOOST_VOLUME == 30,
                  "forced-entry volume must be hardware maximum");
    expect(!sl_audio_policy::elapsed(59999, 0, 60000) &&
           sl_audio_policy::elapsed(60000, 0, 60000),
           "door reminder exact 60-second boundary");
    expect(!sl_audio_policy::elapsed(89999, 0, 90000) &&
           sl_audio_policy::elapsed(90000, 0, 90000),
           "forced boost exact 90-second boundary");
    const uint32_t wrapStart = 0xFFFFFFFFUL - 30000UL;
    expect(!sl_audio_policy::elapsed((uint32_t)(wrapStart + 59999UL),
                                     wrapStart, 60000) &&
           sl_audio_policy::elapsed((uint32_t)(wrapStart + 60000UL),
                                    wrapStart, 60000),
           "door reminder remains correct across millis overflow");
    expect(!sl_audio_policy::elapsed((uint32_t)(wrapStart + 89999UL),
                                     wrapStart, 90000) &&
           sl_audio_policy::elapsed((uint32_t)(wrapStart + 90000UL),
                                    wrapStart, 90000),
           "forced boost remains correct across millis overflow");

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

    // 0.5.28: ночной физический доступ использует Alarm только как транспорт.
    // Ручной quiet и активная тревога остаются независимыми запретами.
    static_assert(sl_audio_policy::NIGHT_ACCESS_PRIORITY ==
                  (uint8_t)SndPriority::Alarm,
                  "night access transport must match quiet-hours threshold");
    expect(sl_audio_policy::nightAccessAllowed(false, false, false),
           "ordinary physical access may speak at night");
    expect(!sl_audio_policy::nightAccessAllowed(true, false, false),
           "manual quiet mode still filters night access");
    expect(!sl_audio_policy::nightAccessAllowed(false, true, false) &&
           !sl_audio_policy::nightAccessAllowed(false, false, true),
           "forced alarm and siren suppress routine night access");
    expect(snd::shouldPreempt(SmartLockSoundPack::FORCED_ENTRY_PRIORITY,
                              sl_audio_policy::NIGHT_ACCESS_PRIORITY),
           "forced-entry voice preempts night access");
    expect(!snd::shouldPreempt(sl_audio_policy::NIGHT_ACCESS_PRIORITY,
                               SmartLockSoundPack::FORCED_ENTRY_PRIORITY),
           "night access never preempts forced-entry voice");
    expect(sl_track::FOLDER_TIME == 1 && sl_track::FOLDER_NAMES == 2 &&
           sl_track::FOLDER_ACTION == 3 && sl_track::ACCESS_GRANTED == 9 &&
           sl_track::EXIT_SCHEDULE_BLOCKED == 33 && sl_track::EXIT_GRANTED == 41,
           "night access keeps the accepted physical MP3 addresses");

    // 0.5.27: ручной START и наблюдение активной загрузки сходятся в одну
    // фразу; после неактивного состояния новый OTA-цикл может звучать снова.
    using OtaPolicy = sl_ota_voice::Policy;
    using OtaCue = sl_ota_voice::Cue;
    using OtaMark = sl_ota_voice::TransferMark;
    constexpr uint32_t OTA_A = 0x10000;
    constexpr uint32_t OTA_B = 0x110000;
    OtaPolicy ota;
    ota.armBoot(false);
    expect(ota.transfer(false) == OtaCue::None, "idle OTA stays silent");
    expect(ota.transfer(true) == OtaCue::Start,
           "remote download start is observed without a kernel event");
    expect(ota.transfer(true) == OtaCue::None && ota.started() == OtaCue::None,
           "event plus state observation never duplicates OTA start");
    expect(ota.transfer(false) == OtaCue::None,
           "finished transfer only rearms the next cycle");
    expect(ota.started() == OtaCue::Start && ota.transfer(true) == OtaCue::None,
           "manual upload event is immediate and deduplicated");
    expect(ota.transfer(false) == OtaCue::None, "manual transfer closes cleanly");

    // RTC-метка обязательна, но успех доказывает только смена A/B-раздела.
    expect(sl_ota_voice::completedTransfer(true, OTA_A, OTA_B),
           "firmware OTA partition switch arms post-boot observation");
    expect(!sl_ota_voice::completedTransfer(false, OTA_A, OTA_B) &&
           !sl_ota_voice::completedTransfer(true, 0, OTA_B) &&
           !sl_ota_voice::completedTransfer(true, OTA_A, 0),
           "missing marker or partition address cannot produce success");
    expect(!sl_ota_voice::completedTransfer(true, OTA_A, OTA_A),
           "ordinary reboot, FS-only and rollback keep the same partition");

    // Обычная перезагрузка не вооружает success даже для VALID и code=0.
    expect(ota.validation(false, true, 60000) == OtaCue::None &&
           ota.postBootSuccess() == OtaCue::None,
           "ordinary validated boot does not announce OTA success");
    const sl_ota_voice::BootObservation pendingFwBoot =
        sl_ota_voice::observeBoot(OtaMark::Firmware, OTA_A, 0, OTA_B);
    OtaPolicy otaEvent;
    otaEvent.armBoot(pendingFwBoot.successEvidence);
    expect(otaEvent.validation(true, false, 60000) == OtaCue::None,
           "pending validation waits");
    expect(otaEvent.postBootSuccess() == OtaCue::Success,
           "post-boot code=0 announces confirmed success");
    expect(otaEvent.postBootSuccess() == OtaCue::None &&
           otaEvent.validation(false, true, 60000) == OtaCue::None,
           "post-boot success cannot duplicate through partition observation");
    const sl_ota_voice::BootObservation pendingWithoutMarker =
        sl_ota_voice::observeBoot(OtaMark::None, 0, 0, OTA_B);
    OtaPolicy otaPendingOnly;
    otaPendingOnly.armBoot(pendingWithoutMarker.successEvidence);
    expect(otaPendingOnly.validation(true, false, 60000) == OtaCue::None &&
           otaPendingOnly.postBootSuccess() == OtaCue::None,
           "PENDING_VERIFY without OTA evidence cannot resurrect success");

    // 0.5.28: полевой OTA может сразу оказаться VALID. Реальная смена раздела
    // вооружает независимый путь, но фраза ждёт 60 с стабильной работы.
    OtaPolicy otaPartition;
    otaPartition.armBoot(true);
    expect(otaPartition.validation(false, true, 59999) == OtaCue::None &&
           otaPartition.validationWatch(),
           "already-VALID OTA waits the stable window");
    expect(otaPartition.validation(false, true, 60000) == OtaCue::Success,
           "VALID after a real partition switch is an independent success path");
    expect(otaPartition.postBootSuccess() == OtaCue::None &&
           otaPartition.validation(false, true, 60001) == OtaCue::None,
           "late event and repeated partition observation cannot duplicate success");
    OtaPolicy otaInvalid;
    otaInvalid.armBoot(true);
    expect(otaInvalid.validation(false, false, 60000) == OtaCue::None &&
           !otaInvalid.successAnnounced(),
           "non-VALID partition never produces a success phrase");
    otaInvalid.armBoot(true);
    otaInvalid.failed();
    expect(otaInvalid.validation(false, true, 60000) == OtaCue::None,
           "failed validation disarms partition fallback");

    // 0.5.29: точная полевая последовательность ручной пары. FW reboot даёт
    // carry только на новом разделе; FS reboot <60 с переносит его ровно раз.
    const sl_ota_voice::BootObservation manualFw =
        sl_ota_voice::observeBoot(OtaMark::Firmware, OTA_A, 0, OTA_B);
    expect(manualFw.successEvidence && manualFw.carryPartition == OTA_B,
           "manual FW first boot creates one-shot FS continuation evidence");
    OtaPolicy otaBeforeFs;
    otaBeforeFs.armBoot(manualFw.successEvidence);
    expect(otaBeforeFs.validation(false, true, 59999) == OtaCue::None,
           "FS upload begins before the first 60-second window expires");
    const sl_ota_voice::BootObservation manualFs =
        sl_ota_voice::observeBoot(OtaMark::Filesystem, OTA_B,
                                  manualFw.carryPartition, OTA_B);
    expect(manualFs.successEvidence && manualFs.carryPartition == 0,
           "marked FS-only reboot carries FW success once on the same partition");
    OtaPolicy otaAfterFs;
    otaAfterFs.armBoot(manualFs.successEvidence);
    expect(otaAfterFs.validation(false, true, 59999) == OtaCue::None &&
           otaAfterFs.validationWatch(),
           "final FS-only boot restarts the stable window");
    expect(otaAfterFs.validation(false, true, 60000) == OtaCue::Success,
           "manual FW plus FS pair announces post-boot success exactly once");
    expect(otaAfterFs.postBootSuccess() == OtaCue::None &&
           otaAfterFs.validation(false, true, 60001) == OtaCue::None,
           "manual pair success has no event or partition duplicate");
    const sl_ota_voice::BootObservation repeatedFs =
        sl_ota_voice::observeBoot(OtaMark::Filesystem, OTA_B,
                                  manualFs.carryPartition, OTA_B);
    expect(!repeatedFs.successEvidence && repeatedFs.carryPartition == 0,
           "consumed FS continuation cannot repeat success");

    // Если вместо FS была обычная перезагрузка, доказательство аннулируется.
    const sl_ota_voice::BootObservation ordinaryMiddle =
        sl_ota_voice::observeBoot(OtaMark::None, 0,
                                  manualFw.carryPartition, OTA_B);
    expect(!ordinaryMiddle.successEvidence && ordinaryMiddle.carryPartition == 0,
           "ordinary reboot before 60 seconds cancels pending FW success");
    OtaPolicy otaCancelled;
    otaCancelled.armBoot(ordinaryMiddle.successEvidence);
    expect(otaCancelled.validation(false, true, 60000) == OtaCue::None &&
           otaCancelled.postBootSuccess() == OtaCue::None,
           "cancelled success stays silent after ordinary reboot");
    const sl_ota_voice::BootObservation standaloneFs =
        sl_ota_voice::observeBoot(OtaMark::Filesystem, OTA_B, 0, OTA_B);
    const sl_ota_voice::BootObservation rollback =
        sl_ota_voice::observeBoot(OtaMark::Firmware, OTA_A, 0, OTA_A);
    expect(!standaloneFs.successEvidence && standaloneFs.carryPartition == 0 &&
           !rollback.successEvidence && rollback.carryPartition == 0,
           "standalone FS-only and rollback never create success evidence");

    // Server FW+FS завершается одной перезагрузкой и не требует FS-переноса.
    OtaPolicy otaServer;
    otaServer.armBoot(manualFw.successEvidence);
    expect(otaServer.validation(false, true, 60000) == OtaCue::Success &&
           otaServer.validation(false, true, 60001) == OtaCue::None,
           "server FW plus FS single-reboot path remains valid and deduplicated");

    if (failures != 0) {
        std::cerr << "Audio contract: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "Audio contract: PASS; phrases=" << (unsigned)count << '\n';
    return 0;
}
