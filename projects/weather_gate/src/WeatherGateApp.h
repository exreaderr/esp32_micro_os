// ============================================================================
// WeatherGateApp.h — ПРИКЛАДНОЙ МОДУЛЬ WEATHER_GATE (стадия W3: полный профиль)
// ============================================================================
// W1: конфиг-схема датчика, минимальный UI, conformance-стенд.
// W2: радиотракт CC1101 + декодер Fine Offset, endpoint /api/dev/radio.
// W3: агрегация уличных показаний (пакет -> снимок + производные:
//     feels-like, интенсивность дождя, код состояния HA), weather-JSON
//     для smart_lock (HTTP /api/dev/weather + MQTT <prefix>/<id>/weather,
//     retained), каналы DataLog (графики uPlot), ПАЗ-проверки домена
//     (датчик давления, молчание эфира), авто-высота по координатам
//     при FULL-сети (разовая запись wx.altitude_m).
// Замбретти — W5.
// ============================================================================
#pragma once

// 5.8.8: единственный источник версии профиля (метка в .bin + getVersion).
// Шкала профиля отвязана от ядра (как у замка 08.09.2026): ведущий 0 =
// «это версия ПРОФИЛЯ». Двухполевая метка MICROOS|ядро|профиль|END.
#define MICROOS_PROFILE_VER 0.9.11

#include <core/Version.h>
#include <core/ModuleBase.h>
#include <services/IUiProvider.h>
#include <drivers/WeatherCore.h>
#include "WgScanCore.h"   // W3.3: чистая логика сканера частоты (0.5.0)
#include "WgZambretti.h"  // W5: прогноз Замбретти (чистая логика, 0.6.0)
#include "WgArchiveRestore.h"  // W7 (0.9.1): восстановление dlog с мастера
#include "WgBackfillServe.h"   // W8 (0.9.7): раздача суток мастеру (backfill)

// ============================================================================
// UI-ПРОВАЙДЕР ПРОФИЛЯ
// ============================================================================
class WeatherGateUi : public IUiProvider {
public:
    static WeatherGateUi& getInstance() {
        static WeatherGateUi instance;
        return instance;
    }

    const char* uiTitle() const override { return "weather_gate"; }

    // 5.9.0 (0.6.3): единая инфо-карточка флота
    const char* uiDisplayName() const override { return "Погодный шлюз"; }
    uint8_t infoCardExtras(char labels[][24], char values[][32],
                           uint8_t maxLines) override;

    /// Публичная карточка на "/" (бюджет ~2 КБ): улица + давление + эфир.
    size_t renderPublicHtml(char* buf, size_t bufSize) override;

    bool handleApi(const char* pathTail, const ShUiRequest& req,
                   char* responseBuf, size_t bufSize,
                   int& statusCode) override;

private:
    WeatherGateUi() = default;
};

// ============================================================================
// МОДУЛЬ
// ============================================================================
class WeatherGateApp : public ModuleBase {
public:
    static WeatherGateApp& getInstance();

    // --- IModule ---------------------------------------------------------
    const char* getName() const override { return "WeatherGateApp"; }
    const char* getVersion() const override { return MICROOS_STR(MICROOS_PROFILE_VER); }   // 0.9.11: профильная telemetry/l2 + HA-сенсор возраста последнего успешного Open-Meteo L2 (null до первого успеха, монотонный millis, retained, обновление 60 с; ядро/weather/weekly неизменны); 0.9.10: heap-фикс — статический переиспользуемый WiFiClient+HTTPClient в forecastTask (arduino-esp32 #8804: пересоздание клиента в отдельной задаче теряло ~380 Б/прогон → task_wdt 15.10 на ~5 сутках; A/B-окно 25 ч без цикла OM дало наклон ровно 0; локализация совместная с ядерной веткой); 0.9.9: W8-fix2 — антидребезг 120 с только на повтор ТОГО ЖЕ окна + одноместная очередь окон (0.9.7/0.9.8 глушили все запросы подряд и теряли пришедшие во время 30-с раздачи: мастер шлёт очередь до 8 суток с 5 с между сессиями — 29.09 ушла в «необслужимые» по сторожу; полевой тест 06.10); 0.9.8: W8-fix — урок №29: getTier децимирует (stride=ceil(total/maxN) от всего файла), снимок суток читаем с maxN=DLOG_HOUR_CAP (stride=1, сырые часы; полевой тест 05.10 дал 4 группы по 7 ч вместо суток); буфер 11,9 КБ разово в heap, при неудаче аллокации молчим (не total=0 — не метить дыру необслужимой); 0.9.7: W8 — backfill зеркала: раздача суток из почасового яруса мастеру по bfreq (кадры W7 дословно, days=1 → total=30, пейсинг 500 мс по millis, пустые кадры легальны, антидребезг 120 с; контракт утверждён веткой 04.10); 0.9.6: W7 — таймаут сборки 60→150 с (pace мастера 500 мс ≈ 105 с поток, просьба ветки 02.10) + переспрос дырок ниже maxSeq (≤8 за 10-с тик, reaskOnce — поток упорядочен, дырка потеряна навсегда; мастер 0.8.6+ обслуживает без разрыва сессии); 0.9.5: диагностика приёма W7 — отложенный на 2 с первый запрос (гонка SUBACK, одобрено веткой 01.10) + прогресс-лог «приём N/210» каждые 10 с; 0.9.4: W7-fix по ответу ветки 01.10 — пустой кадр r:[] с валидным CRC ЛЕГАЛЕН (разреженный архив: окно без данных закрывается пустым кадром, засчитываем как обработанное; раньше отбраковка по nrec>0 заводила шторм переспросов); переспрос битого кадра — не чаще одного на seq за сессию (reaskOnce); ретрай полного запроса через 150 с после таймаута (> антидребезга мастера 120 с — закрыт сценарий OTA-пары, где второй запрос молча игнорировался); 0.9.3: разговорчивая диагностика open-meteo fetch — фаза обрыва одной строкой (текст транспортной ошибки/HTTP-статус + отдельный DNS-резолв; полевой случай 29.09: провайдер заблокировал IP api.open-meteo.com, диагноз вручную curl'ом); 0.9.2: W7-fix — урок №26: heap-образ архива 95 КБ (8×744 записи) не влезал в max block ~61 КБ, nothrow-new молчал → запрос мастеру не уходил (полевой тест 26.09); MAX_REC_PER_CH=192 (7 суток + запас мерджа), образ ~25 КБ, логи на обеих тихих ветках; 0.9.1: W7 — восстановление dlog из архива мастера (MQTT req/resp, кадры ≤240Б, CRC32 zlib, мердж «локальное новее побеждает»; контракт утверждён веткой 20.09); 0.9.0: W6 — сущность HA «на максималках»: cond/fc/storm/trend в weather-JSON, weekly-JSON (daily×7, WgWxWeek) retained онлайн-only, +3 discovery-сенсора; по сети только сырые ASCII-данные, «человеческий язык» — карточка HA без configuration.yaml (решение владельца 17.09); 0.8.0: W5.1 — канонический Замбретти Z 1..32 с ветровой (S+2, W/E+1) и сезонной поправкой (дизайн-нота 16.09); 0.7.5: троттлинг dlog по Issue #4 (адаптивная децимация largest_free_block<32КБ→120/<16КБ→60 точек + опрос графиков не чаще 5 с на фронте); 0.7.4: урок №25 — парсинг open-meteo с якорем "\"current\":{" (годами читали units → вечное «ясно») + честный код из cloud_cover/precipitation (WgWxCode); 0.7.3: abort исходящих HTTP-сессий (SO_LINGER→RST, утечка сокетов open-meteo закрыта, диагноз по pcap); 0.7.2: поле rf.silence_min (сторож «RX, но тишина», ядро 5.9.5); 0.7.1: led.pin дефолт GPIO2 (GPIO5 на гребёнке нет — эррата IO5/IO35 закрыта: это GPIO35; решение владельца 09.09); 0.7.0: W6 — статус-LED WS2812 (WgStatusLedModule, порт эталона мастера); 0.6.3: инфо-карточка флота (ядро 5.9.0); 0.6.2: «Прогноз из сети»; 0.6.1: графики в открытой части + CHK_NAME; 0.6.0: W5
    ModuleId getModuleId() const override { return 0x1000; }      // приложения

    void registerExtensions() override;   // конфиг wx.*, UI, ПАЗ-проверки
    void init() override;
    void start() override;                // подписки, DataLog, conformance
    void stop() override;
    void tick() override;                 // 1 с: пакеты, лог, публикации
    uint32_t getTickIntervalMs() const override { return 1000; }
    void onEvent(int32_t eventId, const ShEventData* data) override;
    bool canHandleEvent(int32_t eventId) const override;

    // --- СНИМОК УЛИЦЫ (для UI и weather-JSON) ------------------------------
    struct Outdoor {
        bool     valid = false;     // был хотя бы один валидный пакет
        uint32_t rxMs = 0;          // millis() приёма
        float    tempC = 0;
        float    humidityPct = 0;
        float    windMs = 0;
        float    gustMs = 0;
        float    rainMmPh = 0;      // интенсивность за часовое окно
        uint16_t dirDeg = 0;
        bool     batteryLow = false;
        uint8_t  deviceId = 0;
    };
    const Outdoor& outdoor() const { return _out; }

    float       feelsLikeC() const;   // wxc::feelsLikeC от снимка
    const char* weatherState() const; // код HA (wxc::weatherState)

    /// Контракт smart_lock {"temp","feels_like","state"} + расширения
    /// (humidity, wind, gust, dir, rain, press_sea, press, rssi, age_s,
    /// batt). smart_lock читает свои три поля — расширения безопасны.
    /// Возвращает длину; если улица невалидна — {"valid":0} (публикация
    /// в MQTT при этом НЕ делается — см. tick).
    size_t weatherJson(char* buf, size_t bufSize) const;

    /// Полная версия для HTTP /api/dev/weather (буфер ядра большой):
    /// компактный контракт + статистика 24 ч из DataLog (tmin24/tmax24/
    /// pmin24/pmax24/wmax24), баротренд и температура BME280 (котельная).
    /// В MQTT НЕ уходит — там бюджет MQTT_BODY_LEN=256 (только компакт).
    size_t weatherJsonFull(char* buf, size_t bufSize) const;

    // --- ДИАГНОСТИКА (W3.2-diag1, конфиг wx.diag) ---------------------------
    /// Мост к protected ModuleBase::log для свободных функций UI-провайдера
    /// (там членства в ModuleBase нет). body — готовая строка (≤90 симв.,
    /// бюджет LOG_BODY_LEN=96); тег модуля подставит ядро. Вызывать ТОЛЬКО
    /// под условием wx.diag — см. s_diagLog() в .cpp.
    void logDiag(const char* body);

    // --- СКАНЕР ЧАСТОТЫ (W3.3, 0.5.0) ---------------------------------------
    // Подбор лучшей частоты приёма по измеренному уровню: сетка ±0.20 МГц
    // вокруг рабочей (окно монолита v5.2), на точке — окно наблюдения,
    // метрики pkt/RSSI/шум. Применение результата — только оператором.
    // receive-only: перестройка = FREQ-регистры + вход в RX (STX нет).
    bool scanActive() const { return _scan.active; }

    // W5: Замбретти + Open-Meteo (чтение — из weatherJson/UI, wg.storm)
    bool    stormActive() const { return _storm; }
    uint8_t forecastIdx() const { return _fcIdx; }
    int8_t  omCode() const { return _omCode; }
    uint32_t omFetchedMs() const { return _omFetchedMs; }
    /// Старт прогона. stepX100: 2|5 (0.02|0.05 МГц), dwellS: 30..120.
    /// false + err — отказ (уже идёт / драйвер нездоров / параметры).
    bool   scanStart(uint16_t stepX100, uint16_t dwellS, char* err, size_t errSize);
    void   scanAbort();                 // отмена: возврат на рабочую частоту
    /// Живая перестройка вне скана (клик по графику/«Применить»): границы
    /// схемы 914–916, readback в лог. Конфиг не пишет — только эфир.
    bool   scanTune(float mhz);
    /// Статус для UI: state/прогресс/таблица точек/рекомендация.
    size_t scanStatusJson(char* buf, size_t bufSize) const;

private:
    WeatherGateApp() = default;

    void scanTick();                    // из tick(): шум, пакеты, перестройка

    void onNewRadioPacket();          // пакет -> снимок, лог, MQTT, событие
    void publishWeatherMqtt();        // retained <prefix>/<id>/weather (+ зеркало)
    void publishL2Telemetry();        // retained <prefix>/<id>/telemetry/l2
    void publishHaDiscovery();        // retained homeassistant/... (E2, 0.3.8)
    void refreshStats24();            // мин/макс 24ч + баротренд из DataLog

    // --- АВТО-ВЫСОТА (wx.lat/wx.lon -> wx.altitude_m, разово) ---------------
    void maybeRequestAltitude();      // условия + постановка флага
    static void altitudeTask(void*);
    static void forecastTask(void*);   // W5: Open-Meteo, периодический  // одноразовая задача: HTTP GET,
                                      // парсинг, ConfigService::set

    Outdoor          _out;
    wxc::RainTracker _rain;
    uint32_t _seenPktSeq     = 0;
    uint32_t _lastPubMs      = 0;
    uint32_t _lastPressLogMs = 0;
    bool     _mqttPubOk      = true;  // последний результат publish (лог по фронту)

    // Статистика 24 ч (кэш; пишется ТОЛЬКО из tick — читатели без гонок)
    float    _mnT24 = 0, _mxT24 = 0, _mnP24 = 0, _mxP24 = 0, _mxW24 = 0;
    int8_t   _trend = 0;            // wxc::baroTrend3h
    float    _deltaP3h = 0;         // сырая дельта гПа/3ч (шторм-флаг, W5)
    uint8_t  _fcIdx = 0;            // wxz::forecastIdx (0 = нет данных)
    bool     _storm = false;        // wxz::stormAlarm(_deltaP3h)
    bool     _statsValid = false;
    uint32_t _lastStatsMs = 0;

    // W5: Open-Meteo (только FULL-сеть; молчаливая деградация).
    int8_t   _omCode = -1;          // WMO weather_code (−1 — не было)
    uint32_t _omFetchedMs = 0;      // millis() последнего успеха
    uint32_t _omNextMs = 0;         // планировщик (60 мин успех / 30 мин сбой)
    uint32_t _lastL2PubMs = 0;      // профильная telemetry/l2, каденс 60 с

    // Каналы DataLog (-1 — не зарегистрирован)
    int8_t _chOutT = -1, _chOutH = -1, _chPress = -1, _chWind = -1, _chRain = -1;

    // Состояние сканера частоты (W3.3). Точки пишутся только из scanTick
    // (task-контекст), читатели HTTP — копию через scanStatusJson.
    struct Scan {
        bool     active = false;
        bool     done   = false;        // прогон завершён штатно (есть таблица)
        uint16_t stepX100 = 2;
        uint16_t dwellS   = 60;
        uint32_t homeX100 = 91500;      // рабочая частота на момент старта
        uint8_t  idx    = 0;
        uint8_t  count  = 0;
        uint32_t pointStartMs = 0;
        uint32_t lastPktSeq   = 0;
        wgs::ScanPoint pts[wgs::SCAN_MAX_POINTS];
    } _scan;

    // Авто-высота
    bool _altRequested  = false;      // есть повод попробовать
    bool _altDone       = false;      // успешно записана (больше не лезем)
    uint32_t _altNextRetryMs = 0;     // неудача -> повтор не раньше часа

    // W7 (0.9.1): восстановление dlog из архива мастера после перепрошивки
    // ФС. Один запрос за загрузку (антидребезг — сторона мастера, 120 с).
    wgar::Image* _archImg = nullptr;  // heap-образ ~25 КБ, только на сборку
    uint32_t _archStartMs = 0;        // таймаут сборки 60 с
    uint32_t _archRetryAtMs = 0;      // 0.9.4: ретрай запроса (>антидребезг 120 с)
    uint32_t _archReqAtMs = 0;        // 0.9.5: отложенный 1-й запрос (гонка SUBACK)
    uint32_t _archProgMs = 0;         // 0.9.5: прогресс-лог приёма каждые 10 с
    uint16_t _archMaxSeq = 0;         // 0.9.6: верх принятых seq (переспрос дырок)
    bool     _archAsked   = false;    // запрос в этой загрузке уже уходил
    bool     _archRetried = false;    // 0.9.4: ретрай уже использован
    void archiveRestoreAsk();                       // триггер запроса
    void archiveRestoreTick();                      // таймаут/финализация
    static void archiveFrameCb(const char* topic, const char* payload);
    void archiveApply();                            // запись ярусов в ФС

    // W8 (0.9.7): backfill зеркала — раздача суток из почасового яруса
    // мастеру по bfreq. Снимок ~2 КБ в статике (heap-образ не нужен,
    // урок №26 конструктивно). Пейсинг 500 мс по millis (урок W7:
    // приёмник мастера — тот же однослотовый mailbox ядра).
    // Антидребезг bfreq 120 с (контракт, утверждён веткой 04.10).
    wgbf::DaySnap _bfSnap;              // снимок суток (активная сессия)
    uint16_t _bfSeq        = 0;         // следующий кадр к отправке
    uint32_t _bfLastMs     = 0;         // метка последнего кадра (пейсер)
    uint32_t _bfLastReqMs  = 0;         // метка последнего ПРИНЯТОГО bfreq
    uint32_t _bfLastFrom   = 0;         // 0.9.9: окно последнего bfreq
    uint32_t _bfLastTo     = 0;         //       (дребезг — только тот же окно)
    uint32_t _bfQueFrom    = 0;         // 0.9.9: одноместная очередь окон
    uint32_t _bfQueTo      = 0;         //       (мастер шлёт сессии через 5 с,
    bool     _bfQuePending = false;     //        а раздача занимает 30 с)
    bool     _bfServing    = false;     // идёт раздача
    bool     _bfEmptyOnce  = false;     // ответ {"seq":0,"total":0} ушёл
    bool     _bfSubscribed = false;     // подписка bfreq оформлена
    bool     _bfReqPending = false;     // запрос принят, ждёт снимка в tick
    uint32_t _bfReqFrom    = 0;
    uint32_t _bfReqTo      = 0;
    void backfillSubscribe();                       // на MQTT_CONNECTED
    static void backfillReqCb(const char* topic, const char* payload);
    void backfillTick();                            // пейсер раздачи
    static volatile bool s_altTaskRunning;
    static volatile bool s_omTaskRunning;   // W5
};
