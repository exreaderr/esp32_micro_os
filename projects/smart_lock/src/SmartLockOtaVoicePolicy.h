// ============================================================================
// SmartLockOtaVoicePolicy.h — однократная профильная озвучка OTA.
// Чистый автомат без Arduino/heap: события шины и наблюдение UpdateService
// сходятся здесь, поэтому дубли и зависимость от одного пути доставки исключены.
// ============================================================================
#pragma once

#include <stdint.h>

namespace sl_ota_voice {

enum class Cue : uint8_t { None, Start, Success };
enum class TransferMark : uint8_t { None, Firmware, Filesystem };

struct BootObservation {
    bool successEvidence;
    uint32_t carryPartition;
};

// Тот же интервал стабильной работы, что использует UpdateService перед
// подтверждением OTA. Нужен и при уже VALID разделе: полевой OTA 0.5.27
// загрузился без PENDING_VERIFY, но success всё равно относится к post-boot.
constexpr uint32_t OTA_STABLE_MS = 60000UL;

inline bool completedTransfer(bool marked, uint32_t previousPartition,
                              uint32_t runningPartition) {
    return marked && previousPartition != 0 && runningPartition != 0 &&
        previousPartition != runningPartition;
}

// Ручная пара FW+FS перезагружается дважды. Доказанный на первой загрузке FW
// success переносится ровно через одну следующую FS-only загрузку на том же
// разделе. Без новой FS-метки carryPartition обнуляется: обычный reboot молчит.
inline BootObservation observeBoot(TransferMark mark, uint32_t previousPartition,
                                   uint32_t carriedPartition,
                                   uint32_t runningPartition) {
    const bool firmwareCompleted = completedTransfer(
        mark == TransferMark::Firmware, previousPartition, runningPartition);
    const bool filesystemContinuation =
        mark == TransferMark::Filesystem && carriedPartition != 0 &&
        runningPartition != 0 && carriedPartition == runningPartition;
    BootObservation result;
    result.successEvidence = firmwareCompleted || filesystemContinuation;
    result.carryPartition = firmwareCompleted ? runningPartition : 0;
    return result;
}

class Policy {
public:
    // Вызывается один раз при старте профиля. Только доказанная смена A/B или
    // её явно помеченное FS-продолжение вооружает success. PENDING_VERIFY сам
    // по себе недостаточен: ordinary reboot не воскрешает отменённое ожидание.
    void armBoot(bool successEvidence) {
        _validationWatch = successEvidence;
        _successAnnounced = false;
    }

    // Событие OTA_EVENT_STARTED: немедленный путь для ручной загрузки.
    Cue started() { return announceStart(); }

    // Наблюдение фактического приёма/скачивания: закрывает и ветку обновления
    // с сервера, где в ядре 5.9.9 событие START не публикуется.
    Cue transfer(bool active) {
        if (!active) {
            _transferAnnounced = false;
            return Cue::None;
        }
        return announceStart();
    }

    // Только code=0 (post-boot validation). Мгновенный success перед reboot
    // сюда не передаётся и по-прежнему намеренно молчит.
    Cue postBootSuccess() {
        if (!_validationWatch) return Cue::None;
        _validationWatch = false;
        return announceSuccess();
    }

    // Наблюдение завершения валидации. valid вычисляется по фактическому
    // состоянию запущенного OTA-раздела, а не по отсутствию события ошибки.
    // Уже VALID после реальной смены раздела ждёт то же окно стабильности.
    Cue validation(bool pending, bool valid, uint32_t uptimeMs) {
        if (!_validationWatch || pending) return Cue::None;
        if (!valid) {
            _validationWatch = false;
            return Cue::None;
        }
        if (uptimeMs < OTA_STABLE_MS) return Cue::None;
        _validationWatch = false;
        return announceSuccess();
    }

    void failed() { _validationWatch = false; }

    bool transferAnnounced() const { return _transferAnnounced; }
    bool validationWatch() const { return _validationWatch; }
    bool successAnnounced() const { return _successAnnounced; }

private:
    Cue announceStart() {
        if (_transferAnnounced) return Cue::None;
        _transferAnnounced = true;
        return Cue::Start;
    }

    Cue announceSuccess() {
        if (_successAnnounced) return Cue::None;
        _successAnnounced = true;
        return Cue::Success;
    }

    bool _transferAnnounced = false;
    bool _validationWatch = false;
    bool _successAnnounced = false;
};

} // namespace sl_ota_voice
