// ============================================================================
// SmartLockApp.h — ПОЛИТИКА ДОСТУПА СКУД (профильный модуль, «голова»)
// ============================================================================
// Сценарии перенесены из монолита smart_lock v2.5.0 (части 3–6) и переложены
// на сервисы 5.0. Доступ и воспроизведение идут через сервисы; единственное
// профильное железное действие 0.5.26 — setVolume(30)/возврат для взлома,
// без прямых play/stop и без изменения состояния AudioService:
//   карта   <- WiegandDriver (DRV_EVENT_WIEGAND_CARD)
//   кто     -> CardStore (база)
//   открыть -> LockControl (openPulse/setTriggerHold)
//   сказать -> AudioService (say/sayRaw, тихий режим — политика профиля)
//   факты   -> ACCESS_EVENT_GRANTED/DENIED (ядро: аудит B3 + MQTT E2)
//              sl_ev::* (доменные: режимы, дверь, база)
// ============================================================================
#pragma once

// 5.8.8: единственный источник версии профиля (метка в .bin + getVersion).
// 08.09.2026: шкала профиля отвязана от ядра (5.5.15 → 0.5.15) — старая
// нумерация была наследием времён, когда версия профиля совпадала с версией
// ядра. Ведущий 0 = «это версия ПРОФИЛЯ», хвост 5.15 сохранён — профиль
// прошёл путь и его история видна (решение владельца 08.09.2026).
// 0.5.32: полевой FAIL F1 — GPIO35 читался, но не блокировал сеть. LockControl
// инициализируется до NetworkService, временно подаёт net.enabled=false и в
// start() восстанавливает сохранённое true до первой записи конфигурации.
// SmartLockApp.cpp, доступ, звук, OTA и исправление E6 0.5.31 не изменены.
// 0.5.31: полевой FAIL E6 исправлен только в SmartLockStatusLed: жёлтый EXIT
// использует фактический isExitAllowedNow(), а ACCESS_EVENT_DENIED подписан
// через EventBus для красной вспышки 3 с. Доступ, звук и OTA не изменены.
// 0.5.30: OTA-метки перенесены из RTC_DATA_ATTR в .noinit — по аналогии с
// bootloop-хранилищем ядра они теперь действительно переживают ESP.restart().
// Исправляет полевой FAIL server single-reboot 0.5.29: метка обнулялась до start().
// 0.5.29: доказанный post-boot FW success переживает промежуточную FS-only
// перезагрузку штатной ручной пары FW+FS и звучит один раз после финальных 60 с.
// Обычная перезагрузка и standalone FS-only по-прежнему отменяют ожидание.
// 0.5.28: post-boot OTA success подтверждается профильной RTC-меткой и сменой
// A/B-раздела даже при уже VALID состоянии; ночью звучат только разрешённые
// физические карта/EXIT и запрещённый расписанием EXIT. Сервис ночью молчит.
// 0.5.27: OTA start дедуплицирован; ACCEPT-ключи с track=0 получают
// автоподстановку имени в форме редактирования.
// Ядро строго 5.9.9, новых полей конфигурации нет.
// 0.5.26: дверное предупреждение повторяется каждые 60 с и проходит тихие
// часы на дневной/ночной громкости; взлом усиливается до 30 на 90 с с возвратом
// к расписанию и немедленным снятием по двери/ПАЗ. Ядро строго 5.9.9.
// 0.5.25: исправления первой полевой матрицы: FIFO greeting → name → verdict;
// аварийные фразы играются напрямую из /03 без команды 0x13; успешное ручное
// восстановление NVS-базы озвучивается. Ядро остаётся строго 5.9.9.
// 0.5.24: greeting-first /01 → /02 → /03/009; полный кросс-аудит служебных
// фраз, сетевой антифлуд, новые вердикты доступа/выхода и профильные аварии.
// Ядро остаётся 5.9.9; Safe Mode намеренно без голоса. Сирена — /04/099.mp3.
// 0.5.23: name-first подготовлен и проверен, на рабочий замок не установлен.
// 0.5.22: промежуточный вариант с /03/029.mp3 отклонён, к установке не принят.
// 0.5.21: добавлена регистрация SmartLockStatusLed — иначе GPIO12 молчал.
// 0.5.20: последняя вкладка «Настройки» — все видимые группы /api/config,
// включая звук, индикацию и считыватель; ядро и схема конфигурации не меняются.
#define MICROOS_PROFILE_VER 0.5.32

#include <core/Version.h>
#include <core/ModuleBase.h>
#include "SmartLockEvents.h"
#include "CardDbFormat.h"   // SlUser
#include "SmartLockOtaVoicePolicy.h"

// Причины отказа (code события ACCESS_EVENT_DENIED)
enum class SlDenyReason : int32_t {
    UNKNOWN_CARD = 1, EXPIRED = 2, SCHEDULE_BLOCK = 3, NOT_PROVISIONED = 4,
    BLOCKED_CARD = 5   // карта в базе, но заблокирована (потеряна)
};

class SmartLockApp : public ModuleBase {
public:
    static SmartLockApp& getInstance();

    // --- IModule ---------------------------------------------------------
    const char* getName() const override { return "SmartLockApp"; }
    const char* getVersion() const override { return MICROOS_STR(MICROOS_PROFILE_VER); }   // 0.5.19: персонифицированные веб-открытия идут в счётчик проходов жильца (findByName→recordUse, решение владельца 22.10; MQTT/«Админ (веб)» не считаются); эндпоинт lock/users/export (админ) — снимок базы для мастера; 0.5.18: таймаут кадра Wiegand в конфиг (lock.wg_frame_ms, умолчание 100 мс — ST-PR012EHM-BK на изолированном входе даёт паузу посреди кадра; полевой лог 21.10: пары noise с суммой ровно 26); лог шума с суммой бит за 500 мс; 0.5.17: статус-лента WS2812 (SlStatusLed, 3 LED: замок/кнопка/ПАЗ, поля led.* — решение владельца 11.09); 0.5.16: единая инфо-карточка флота (uiDisplayName «Умный замок», extras «Циклов замка»; ядро 5.9.0); 0.5.15: шкала профиля отвязана от ядра (была 5.5.15), двухполевая версия OTA (ядро 5.8.8); 5.5.14: правило 23, зеркало blocked/expiry     // 5.5.14: правило 23 — порядок вкладок (Сеть, ПАЗ, Система, Админ → профильные), «Служебные» не отображаются (web); правило зеркала — веб-доступ чтит blocked/expiry как карта (репорт 03.09)
    ModuleId getModuleId() const override { return 0x1002; }   // профиль

    void registerExtensions() override;   // конфиг lock.*, SoundPack
    void init() override;
    void start() override;
    void stop() override;
    void tick() override;
    uint32_t getTickIntervalMs() const override { return 100; }
    void onEvent(int32_t eventId, const ShEventData* data) override;
    bool canHandleEvent(int32_t eventId) const override;

    // --- СОСТОЯНИЕ (для API / health-checks) ---------------------------------
    LockMode getMode() const { return _mode; }
    bool isDoorAlarm() const { return _doorAlarm; }
    bool isForcedAlarm() const { return _forcedAlarm; }
    const char* getLastCard() const { return _lastCard; }
    const char* getLastUser() const { return _lastUser; }

    // --- КОМАНДЫ (API, MQTT, мастер-ключ) --------------------------------------
    /// Дистанционное открытие (веб/MQTT). userName — жилец, чей ПИН принят
    /// (per-user ПИН: открытие тоже персонифицировано — «последний доступ»).
    void remoteOpen(SlOpenSource source, const char* userName = nullptr);

    /// Журнал отказа веб-доступа по blocked/expiry (правило зеркала,
    /// 03.09.2026). Вызывает SmartLockUi — сам он не ModuleBase, а log()
    /// ядра protected. reason: "blocked" | "expired" | "expired_notime".
    void logWebDeny(const char* userName, const char* reason) const;
    /// Смена режима извне (API). Возвращает новый режим.
    void setMode(LockMode mode);
    /// Режим чтения карты для веб-UI (10 с, монолит: web_read_mode).
    void startWebRead();
    bool isWebReadActive() const { return _webReadActive; }
    /// Карта, пойманная в web-read ("" — ещё нет; читается после события).
    const char* webReadCard() const { return _webReadCard; }

    /// Разрешена ли кнопка выхода СЕЙЧАС (политика расписания + Fail-Safe
    /// при мёртвом RTC). Используют и кнопка, и веб-статус («РАЗРЕШЕНА»).
    bool isExitAllowedNow() const;

    /// Сброс флага ПАЗ оператором (монолит: /api/paz/reset): снять тревоги
    /// и заглушить сирену, не дожидаясь закрытия двери.
    void resetAlarms();

    // --- ПОГОДА ОТ УД (внешняя MQTT-подписка) ---------------------------------
    /// HA (сегодня) или своя метеостанция (завтра) публикует в топик
    /// lock.weather_topic JSON: {"temp":20.6,"feels_like":21.0,"state":"rainy"}
    /// или короткие алиасы монолита: {"temp":20.6,"feel":21.0,"text":"rainy"}.
    /// state/text — код weather-элемента HA (rainy, sunny, cloudy...);
    /// перевод в русский — карта weatherMap в панели (дословно из монолита).
    bool weatherValid() const { return _wxValid; }
    float weatherTemp() const { return _wxTemp; }
    float weatherFeelsLike() const { return _wxFeel; }
    const char* weatherState() const { return _wxState; }

private:
    SmartLockApp() = default;

    // --- Сценарии (монолит: loop-обработка карты, часть 6) --------------------
    void handleCard(const char* cardHex);
    void handleMasterCard();
    void handleExitButton();
    void handleDoorOpen();
    void handleDoorClosed();
    void grantAccess(const char* card, const SlUser* user);
    void denyAccess(const char* card, SlDenyReason reason, const char* phrase);

    // --- Home Assistant discovery (E2): устройство объявляет себя само ------
    /// Discovery-конфиги (retained) + первичные состояния. Вызывается на
    /// каждый CONNECT: брокер без нашего конфига (сброс/новый) восполняется.
    void publishHaDiscovery();
    /// Retained-состояния сущностей: замок/дверь/тревога.
    void publishHaStates();
    /// Проброс ядерной cmd/<verb>: «open» -> remoteOpen(MQTT).
    static bool onMqttCmd(const char* verb, const char* body);

    // --- Озвучка с политикой тихого режима (lock.quiet_mode) ------------------
    /// Тихий режим монолита: звучат ТОЛЬКО критические тревоги
    /// (sl_track::allowedInQuietMode). actionTrack — номер фразы в папке 03
    /// для сверки с белым списком.
    bool sayFiltered(const char* phrase, uint8_t actionTrack);
    /// Цепочка приветствия: время суток -> имя -> «доступ разрешён».
    void playGreeting(const SlUser* user);
    /// Подтверждённые сетевые отключения; reconnect до таймера отменяет пару.
    void tickVoiceTimers();
    bool sayRateLimited(const char* phrase, uint8_t actionTrack,
                        uint32_t& lastMs, uint32_t intervalMs);
    /// 0.5.27: единый профильный автомат OTA-озвучки без изменения ядра.
    void tickOtaVoice();
    void playOtaCue(sl_ota_voice::Cue cue, const char* origin);
    /// 0.5.28: единый профильный признак тихих часов для ночного доступа и
    /// громкости взлома; новых полей конфигурации нет.
    bool isNightHours() const;
    /// 0.5.26: профильное усиление только взлома. Общий AudioService и его
    /// схема не меняются; после 90 с/снятия возвращается текущий день/ночь.
    uint8_t scheduledAudioVolume() const;
    void startForcedVolumeBoost();
    void tickForcedVolumeBoost();
    void stopForcedVolumeBoost();

    // --- Данные -----------------------------------------------------------------
    LockMode _mode = LockMode::NORMAL;

    // Дверь/тревоги
    bool _doorAlarm = false;        // «дверь открыта долго»
    bool _doorReminderSuppressed = false; // после ПАЗ — до нового цикла двери
    bool _forcedAlarm = false;      // «взлом»: открыта без разблокировки
    uint32_t _lastUnlockMs = 0;     // для детекта взлома
    uint32_t _lastDoorVoiceMs = 0;  // первое предупреждение + повтор каждые 60 с
    bool _forcedVolumeBoost = false;
    uint32_t _forcedBoostStartMs = 0;
    uint32_t _forcedBoostLastAssertMs = 0;

    // Кнопка выхода
    // (сырой факт — от LockControl; расписание проверяем здесь)

    // Веб-чтение карты
    bool _webReadActive = false;
    uint32_t _webReadStart = 0;
    char _webReadCard[9] = "";
    static constexpr uint32_t WEB_READ_TIMEOUT_MS = 10000;

    // 0.5.18: окно суммирования бит шума Wiegand — фрагменты одного
    // кадра, разнесённые паузой, в логе видны как «N, всего за окно 26»,
    // а не как серия наводок.
    uint32_t _noiseWinStartMs = 0;
    uint32_t _noiseWinBits = 0;
    static constexpr uint32_t NOISE_WINDOW_MS = 500;

    // 0.5.24: голосовая машина состояний сети/MQTT. Отключение озвучивается
    // после 5 с устойчивости; короткий reconnect не порождает пару фраз.
    enum class VoiceLinkState : uint8_t { UNKNOWN, UP, DOWN };
    VoiceLinkState _netVoiceState = VoiceLinkState::UNKNOWN;
    VoiceLinkState _mqttVoiceState = VoiceLinkState::UNKNOWN;
    bool _netEverUp = false;
    bool _mqttEverUp = false;
    bool _netDownPending = false;
    bool _mqttDownPending = false;
    bool _netDownAnnounced = false;
    bool _mqttDownAnnounced = false;
    bool _mqttResumeAfterNet = false;
    uint32_t _netDownSinceMs = 0;
    uint32_t _mqttDownSinceMs = 0;
    uint32_t _lastNetDownVoiceMs = 0;
    uint32_t _lastMqttDownVoiceMs = 0;
    static constexpr uint32_t LINK_DOWN_CONFIRM_MS = 5000;
    static constexpr uint32_t LINK_DOWN_REPEAT_MS = 60000;

    // OTA: начало по событию/фактической загрузке, успех только после VALID.
    sl_ota_voice::Policy _otaVoice;

    // Точечные системные уведомления: RTC по переходам, остальные — с
    // ограничением повторов; LOW_SPACE не повторяется каждую минуту.
    bool _rtcErrorAnnounced = false;
    bool _storageLowVoiceDone = false;
    uint32_t _lastConfigSaveErrorVoiceMs = 0;
    static constexpr uint32_t SERVICE_VOICE_REPEAT_MS = 60000;

    // Последнее событие (для API)
    char _lastCard[9] = "None";
    char _lastUser[65] = "";

    // Погода от УД (кэш последнего сообщения брокера). Кэш персистентный
    // (/wx_cache.json): урок 5.0.x — после ребута карточка висела в
    // «Синхронизация…» до ближайшей публикации HA (до 15 мин), хотя данные
    // на устройстве уже были. Пишем на каждое валидное сообщение (редко,
    // обычно 1/15 мин — износ флеша ничтожен), читаем в start().
    static void onWeatherMqtt(const char* topic, const char* payload);
    void parseWeather(const char* payload);
    void saveWeatherCache();
    void loadWeatherCache();
    bool  _wxValid = false;
    float _wxTemp = 0.0f;
    float _wxFeel = 0.0f;
    char  _wxState[16] = "";

    // --- Даталоггер (п.5): каналы профиля в ядерном DataLogService --------
    // cpu_t/heap — сэмпл из TelemetryService.snapshot() раз в 60 с (tick);
    // wx_t — точка на каждое сообщение погоды (обычно 1/15 мин).
    int8_t   _chCpu  = -1;
    int8_t   _chHeap = -1;
    int8_t   _chWx   = -1;
    uint32_t _lastDlogMs = 0;
    static constexpr uint32_t DLOG_SAMPLE_MS = 60000;
    // Авто-чистка просроченных временных ключей (решение владельца
    // 03.09.2026): проверка раз в 60 с, чистка при смене штампа суток
    // (покрывает и полночь, и «устройство было выключено ночью»).
    uint32_t _lastPurgeCheckMs = 0;
    static constexpr uint32_t PURGE_CHECK_MS = 60000;
    int _purgeDay = -1;                     // tm_year*400+tm_yday; -1 = ещё не было
};
