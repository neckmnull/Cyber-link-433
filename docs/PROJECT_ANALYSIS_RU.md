# StealthMesh (cyber-link 433) — полный разбор репозитория

Дата анализа: 2026-10-22. Ветка `main`, последний коммит `f76012e`
(«feat: add isolated ESP32-C6 dual STM32 UART transport»).

Документ описывает, **как реально устроен и работает код**, а не целевую архитектуру.
Источник истины по заявленным возможностям — [`PROJECT_STATUS.md`](PROJECT_STATUS.md).

---

## 1. Что это за проект в одном абзаце

Исследовательский прототип автономной радиосвязи «точка-точка» на ESP32 с UART-радиомодулем
E32 (433 МГц), который в будущем должен вырасти в mesh-платформу. Сейчас прошивка написана на
**нативном ESP-IDF v5.4.1** (без Arduino) и умеет собираться под два независимых target:

| Target | Назначение | Что делает по умолчанию |
|---|---|---|
| `esp32c3` (по умолчанию) | Legacy-путь: E32-радио, Wi-Fi AP, HTTP-чат, OLED, зуммер | Печатает `BASELINE_READY` и **ничего не запускает** |
| `esp32c6` | Новый путь: два UART-канала к двум STM32 | Печатает `C6_READY` и **ничего не запускает** |

Всё «опасное» (радио, Wi-Fi, HTTP, UART к STM32) включается только явным opt-in, а в
`release`-профиле legacy-режим запрещён на этапе компиляции. Mesh-маршрутизации,
аутентифицированной криптографии и реальной защиты пока **нет**.

---

## 2. Структура репозитория

```text
StealthMesh/
├── CMakeLists.txt              Корневой проект ESP-IDF: профиль, target, sdkconfig defaults, проверка IDF 5.4.1
├── sdkconfig.defaults          Defaults для ESP32-C3 (legacy выключен, консоль USB-JTAG)
├── sdkconfig.c6.defaults       Defaults для ESP32-C6 (legacy и STM32-транспорт выключены)
├── config/sdkconfig.{dev,staging,release}   Оптимизация и уровень логов по профилю
├── firmware/
│   ├── config/
│   │   ├── build_config.h        Compile-time guard'ы: legacy opt-in, запрет в release, секреты, имя профиля
│   │   ├── hardware_profile.h    Пины ESP32-C3 (E32, OLED, зуммер, eco-кнопка) — предварительные
│   │   ├── hardware_profile_c6.h Пины UART для STM32 на ESP32-C6 + флаг PINOUT_CONFIRMED=0
│   │   └── secrets.example.h     Шаблон локального secrets.h (в git не коммитится)
│   └── src/                      Единственный ESP-IDF компонент
│       ├── CMakeLists.txt        Выбор набора исходников по target
│       ├── Kconfig / Kconfig.projbuild   Опции menuconfig
│       ├── idf_component.yml     Зависимости: idf==5.4.1, u8g2 по commit
│       ├── main.cpp              app_main(): развилка C3/C6 и opt-in
│       ├── hardware.*            [C3] GPIO, UART1→E32, I2C→OLED (u8g2), LEDC→зуммер
│       ├── protocol.*            [C3] текстовые радио-кадры, XOR-checksum, экранирование, разбор форм
│       ├── legacy_crypto.*       [C3] «исторический» DH + AES-256-CBC через mbedTLS
│       ├── legacy.*              [C3] главный цикл: сессия, NVS, Wi-Fi AP, приём/ACK, eco-режим
│       ├── web.*                 [C3] HTTP-сервер и встроенная lab-страница
│       ├── stm32_protocol.*      [C6] бинарный framing с CRC-16/CCITT и потоковым декодером
│       └── stm32_transport.*     [C6] UartTransport / DualTransport поверх драйвера UART
├── tests/
│   ├── test_phase0.py            Статические проверки манифестов, CI, пинов, web-кода, guard'а секретов
│   ├── protocol_tests.cpp        Host-тесты protocol.cpp
│   └── stm32_protocol_tests.cpp  Host-тесты stm32_protocol.cpp
├── tools/
│   ├── test_protocol.py          Компилирует и запускает оба C++ теста на хосте (g++/clang++)
│   ├── test_build_config.py      15 compile-only кейсов для build_config.h
│   └── check_secrets.py          Ищет в tracked-файлах secrets.h / *.pem / маркеры приватных ключей
├── frontend/mockups/             Автономный UI-макет (HTML/CSS/JS), к прошивке НЕ подключён
├── docs/                         Статус, roadmap, план P0, baseline, C6-транспорт, design-предложения, презентация
└── .github/workflows/firmware.yml  CI: host-тесты + сборки dev/staging/release, C6 и legacy opt-in
```

Не в git (игнорируются или untracked): `.pio/`, `.venv/`, `scratch/` (локальные логи проверок),
`build-install.*`, а также новые файлы презентации `docs/PRESENTATION_*_RU.md`, `docs/StealthMesh.pptx`.

---

## 3. Как работает сборка

### 3.1. Корневой `CMakeLists.txt`

1. Принимает `STEALTHMESH_PROFILE` ∈ {`dev`, `staging`, `release`} (иначе `FATAL_ERROR`).
2. Принимает `IDF_TARGET` ∈ {`esp32c3`, `esp32c6`}, по умолчанию `esp32c3`.
3. Кладёт `sdkconfig` внутрь каталога сборки (`-B build/<имя>`), поэтому профили не смешиваются.
4. Собирает `SDKCONFIG_DEFAULTS` = target-defaults + `config/sdkconfig.<profile>`.
5. Добавляет `firmware/src` как компонент и требует ровно ESP-IDF **5.4.1**.

### 3.2. Компонент `firmware/src/CMakeLists.txt`

| Target | Исходники | Зависимости IDF |
|---|---|---|
| `esp32c6` | `main`, `stm32_protocol`, `stm32_transport` | `driver`, `esp_system` |
| `esp32c3` | `main`, `hardware`, `legacy`, `legacy_crypto`, `web`, `protocol` | driver, esp_timer, esp_wifi, esp_netif, esp_event, esp_http_server, nvs_flash, mbedtls, …, `u8g2` |

Также определяются макросы `STEALTHMESH_PROFILE_<DEV|STAGING|RELEASE>=1` и
`STEALTHMESH_TARGET_ESP32C6=1` для C6; стандарт C++17.

### 3.3. Профили

| Профиль | Оптимизация | Логи | Legacy opt-in |
|---|---|---|---|
| dev | Debug | DEBUG | разрешён |
| staging | Size | INFO | разрешён |
| release | Size | WARN | **ошибка компиляции** |

### 3.4. Команды

```sh
idf.py -B build/dev -DSTEALTHMESH_PROFILE=dev build                       # ESP32-C3
idf.py -B build/c6 -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build   # ESP32-C6
```

---

## 4. Конфигурационные guard'ы (`build_config.h`)

Этот заголовок — центральный «предохранитель». Порядок логики:

1. Подключает `sdkconfig.h` (на ESP) и, если есть, локальный `secrets.h`.
2. `STEALTHMESH_ENABLE_LEGACY`: явный `#define` из `secrets.h` имеет приоритет над Kconfig
   `CONFIG_STEALTHMESH_ENABLE_LEGACY`; по умолчанию `0`. Значение не 0/1 → `#error`.
3. Если профиль `release` и legacy включён → `#error "Unsafe legacy radio and HTTP service are forbidden in release profile"`.
4. Алиас `STEALTHMESH_MASTER_PASS` → `CYBER_LINK_433_MASTER_PASS` (обратная совместимость).
5. Legacy включён, но нет мастер-секрета или Wi-Fi пароля → `#error`. Выключен → пустые заглушки.
6. ID устройства/пира по умолчанию `Device_A` / `Device_B`.
7. Аналогичный 0/1-переключатель `STEALTHMESH_C6_ENABLE_STM32_TRANSPORT`.
8. `STEALTHMESH_PROFILE_NAME` для вывода в лог.

---

## 5. Точка входа: `main.cpp`

```text
app_main()
├── ESP32-C6
│   ├── печать "StealthMesh ESP-IDF | profile=… | hardware=ESP32-C6-LCD-1.47"
│   ├── транспорт выключен (по умолчанию) → "C6_READY: STM32 transport disabled …", return
│   └── транспорт включён
│       ├── PINOUT_CONFIRMED == 0 → #error на этапе компиляции
│       └── иначе: static DualTransport(a, b).begin() → "STM32 transport ready: channels A/B", return
└── ESP32-C3
    ├── печать "… hardware=unverified"
    ├── legacy выключен (по умолчанию) → "BASELINE_READY: legacy disabled; …", return
    └── legacy включён → legacy::run()  (бесконечный цикл)
```

Важно: в C6-ветке после `begin()` функция `app_main` возвращается и **никакая задача не
вызывает `poll()`/`send()`** — транспорт инициализирован, но пока не используется.

---

## 6. ESP32-C3 legacy-путь (включается только opt-in)

### 6.1. Железо (`hardware.cpp`, `hardware_profile.h`)

| Функция | Реализация |
|---|---|
| Радио E32 | UART1, 9600 8N1, TX=GPIO21, RX=GPIO20; M0/M1 = GPIO3/4 (режим), AUX = GPIO7 (готовность) |
| OLED | SSD1306 128×64, I2C 0x3C, SDA=5 / SCL=6, через u8g2 C API с собственными callback'ами I2C/delay |
| Зуммер | LEDC, GPIO10, 10-бит, частота 100–10000 Гц, длительность 10–2000 мс (неблокирующий: `tick()` гасит) |
| Eco-переключатель | GPIO1, вход с подтяжкой, активный низкий |
| Консоль | USB Serial/JTAG (GPIO18/19), потому что GPIO20/21 заняты под UART |

`radio_mode(true)` ставит M0=M1=1 (режим конфигурации E32), `false` — нормальный режим.

### 6.2. Запуск `legacy::run()`

1. **Валидация провижининга**: корректные ID, ID ≠ peer, Wi-Fi пароль 8–63 байта и не
   `12345678`, мастер-секрет ≥ 16 байт, не начинается с `replace-with-`. Иначе — лог ошибки и выход
   (Wi-Fi/радио не стартуют).
2. **NVS**: `nvs_flash_init` + namespace `link_idf`. Любая ошибка → выход **без автостирания**.
3. **Настройки**: дефолт SSID `Node_<id>`, пароль из `secrets.h`; если в NVS есть blob `settings`
   (struct `Settings` v1) и он валиден — используется он; если blob битый — выход.
4. `master = SHA-256(master_password)`; создаётся mutex.
5. `hardware::init()`, затем `configure_radio()`: ждёт AUX, пишет 6 байт `C0 00 00 1A 17 <power>`
   (power = 0x44 или 0x47), переводит модуль в нормальный режим, чистит RX-буфер. Успех означает
   лишь «AUX готов», не подтверждение конфигурации.
6. `start_wifi()`: точка доступа WPA2-PSK, канал 1, максимум 2 клиента, IP 192.168.4.1.
7. `web::start()` — HTTP-сервер.
8. **Главный цикл** (каждые 10 мс, под mutex):
   - eco-переключатель: выключает Wi-Fi, гасит экран и включает `bootloader_random` как
     источник энтропии (и обратно);
   - `tick()` зуммера; отложенная перезагрузка после сохранения настроек;
   - таймаут обмена ключами (15 с);
   - отложенная отправка ACK (`K`) через 200 мс, окно повтора 3 с;
   - сборка строки из UART до `\n`, игнор `\r`, сброс при переполнении (>1024) или `\0`, сброс
     незавершённой строки через 3 с тишины → `receive(line)`.

### 6.3. Радио-протокол (`protocol.cpp`)

Текстовые ASCII-кадры, разделённые `\n`:

```text
H1|sender|target|base64|xx   — инициатор обмена ключами
H2|sender|target|base64|xx   — ответ на обмен
M|sender|target|base64|xx    — сообщение
K|sender|target|xx           — ACK
```

- `xx` — XOR всех байт до последнего `|` в hex (это **не MAC**, подделывается тривиально).
- ID: 1–32 символа `[A-Za-z0-9_-]`. Кадр ≤ 1024 байт, только печатные ASCII.
- `parse()` строго проверяет число полей, тип, ID, непустой payload.
- Принимаются только кадры, где `target == мой id` и `sender == текущий peer`.

### 6.4. «Криптография» (`legacy_crypto.cpp`) — небезопасная, для совместимости

```text
Rekey (A → B):
  A: priv_a ∈ [1000, 49000)        pub_a = 16807^priv_a mod (2^31−1)
  A → B: H1 | AES-CBC_master( str(pub_a) )
  B: priv_b, pub_b; B → A: H2 | AES-CBC_master( str(pub_b) )
  обе стороны: session = SHA-256( little-endian uint64( pub_peer^priv mod p ) )
Сообщение:
  M | base64( IV(16) || AES-256-CBC_session(PKCS#7(text)) )
```

Почему это небезопасно (подтверждено и в `PROJECT_STATUS.md`):
- модуль 31 бит и ~48 000 возможных приватных значений → ключ перебирается мгновенно;
- нет аутентификации DH → MITM (защищает только общий мастер-пароль);
- master key = простой SHA-256 пароля без KDF;
- CBC без MAC/AEAD → нет целостности; нет sequence/replay-защиты;
- ACK не привязан к сообщению и подделывается.

Положительное: строгая проверка base64/паддинга, ограничения размеров, обнуление
ключей и plaintext через `mbedtls_platform_zeroize`, IV из `esp_fill_random`.

### 6.5. HTTP / Web UI (`web.cpp`)

| Маршрут | Метод | Что делает |
|---|---|---|
| `/` | GET | Страница чата (HTML) |
| `/app.js` | GET | Скрипт: отправка форм через `fetch`, опрос `/upd` раз в секунду |
| `/upd` | GET | JSON: `id`, `peer`, `session`, `radio_ready`, последние 4 записи лога |
| `/wifi` | GET | Форма настроек (пароль никогда не возвращается) |
| `/send` | POST | `to`, `msg` → `legacy::send` |
| `/hnd` | POST | `to` → `legacy::rekey` (смена пира + H1) |
| `/save` | POST | SSID, пароль, power (68/71), частота, длительность, mute → NVS, перезагрузка через 5 с |
| `/test_sound` | POST | Пищит текущими настройками |

Защитные меры: каждый POST требует заголовок `X-StealthMesh: lab` (CSRF-барьер для браузера,
**не** аутентификация), `Content-Type` строго urlencoded, тело ≤ 4096 байт, максимум 8 полей,
без дубликатов; заголовки CSP, `X-Frame-Options: DENY`, `nosniff`, `no-store`; вывод через
`textContent` и HTML/JSON-экранирование. Отсутствуют: PIN/сессии, HTTPS, rate limiting.

Коды ответов осмысленны: `202` = «UART принял, доставка неизвестна», `409` = «сначала rekey»,
`503` = eco/перезагрузка/радио занято.

---

## 7. ESP32-C6 → 2× STM32 путь

### 7.1. Аппаратный профиль

Плата Waveshare ESP32-C6-LCD-1.47. Кандидатная распиновка (не подтверждена):

| Канал | UART | TX | RX | Node ID |
|---|---|---|---|---|
| A | UART0 | GPIO16 | GPIO17 | 1 |
| B | UART1 | GPIO18 | GPIO19 | 2 |

115200 бод, буферы RX/TX по 1024 байта. `STEALTHMESH_C6_PINOUT_CONFIRMED 0` блокирует
компиляцию при включённом транспорте.

### 7.2. Бинарный framing (`stm32_protocol.cpp`)

```text
| 0xA5 | ver=1 | node(1|2) | type(1 Data,2 Ack,3 Error) | len LE (2) | payload 0..256 | CRC16 BE |
```

CRC-16/CCITT (poly 0x1021, init 0xFFFF) по полям от `ver` до конца payload.
`Decoder` — конечный автомат по байтам: ищет SOF, проверяет заголовок сразу после 6 байт,
ждёт полный кадр, проверяет CRC; при ошибке сбрасывается и, если текущий байт = SOF,
начинает новый кадр с него (ресинхронизация). Работает с фрагментированным вводом.

### 7.3. Транспорт (`stm32_transport.cpp`)

- `UartTransport::begin()` — валидация конфигурации, `uart_param_config`, `uart_set_pin`,
  `uart_driver_install`; `end()` удаляет драйвер и сбрасывает декодер.
- `send()` кодирует кадр и пишет его целиком.
- `poll()` неблокирующе читает до 128 байт и прогоняет их через декодер, считая `rx_errors`.
- `DualTransport` поднимает A, затем B; при сбое B откатывает A.

---

## 8. Тесты и CI

### 8.1. Локальные проверки (не требуют ESP-IDF)

```sh
python -m unittest discover -s tests -v
python tools/test_build_config.py --compiler g++
python tools/test_protocol.py --compiler g++
python tools/check_secrets.py
git diff --check
```

Результат прогона при анализе (Windows, llvm-mingw g++):

| Проверка | Результат |
|---|---|
| `unittest` (10 тестов) | OK |
| `test_build_config.py` (15 кейсов) | все PASS |
| `test_protocol.py` (оба C++ теста) | PASS |
| `check_secrets.py` | 0 нарушений |
| `git diff --check` | чисто |

Сборка прошивки через `idf.py` в рамках анализа **не запускалась** (ESP-IDF в окружении не проверялся).

### 8.2. Что покрывают тесты

- `test_phase0.py`: закреплённая версия IDF и u8g2, профили без legacy, C6 fail-closed,
  отсутствие Arduino-заголовков и `.ino`, наличие нужных CI-джобов, `textContent` вместо
  `innerHTML`, POST-маршруты, уникальность пинов C3 и отсутствие GPIO18/19, guard секретов.
- `protocol_tests.cpp`: ID, checksum, разбор всех типов кадров и негативные случаи, границы
  1024 байт, HTML/JSON-экранирование, URL-декодирование, разбор форм.
- `stm32_protocol_tests.cpp`: encode/decode, фрагментация, неверные version/node/type/length/CRC,
  шум перед кадром, восстановление после битого кадра, лимит 256/257 байт.

### 8.3. GitHub Actions (`firmware.yml`)

| Job | Что делает |
|---|---|
| `host-tests` | Python 3.11: все проверки из 8.1 |
| `firmware` | Матрица dev/staging/release в контейнере `espressif/idf:v5.4.1` |
| `c6-build` | Сборка ESP32-C6 с безопасными defaults |
| `legacy-build` | Генерирует синтетический `secrets.h`, собирает legacy в dev и **проверяет, что release падает** с нужной ошибкой |

---

## 9. Frontend-макет (`frontend/mockups/`)

Статический Material-3-подобный UI (Chats / Network / Device / Settings), открывается
напрямую `index.html`. Все действия локальные: диалоги, фильтры, демо-черновики, тёмная тема,
навигация по hash. Явно помечен как демо — **не обращается к прошивке и Device API**.
Встроенная lab-страница прошивки (`web.cpp`) — это отдельный, минимальный UI.

---

## 10. Документация (`docs/`)

| Файл | Содержание |
|---|---|
| `PROJECT_STATUS.md` | Аудированная матрица возможностей и известные риски — главный источник истины |
| `PHASE0_BASELINE.md` | Сборка, opt-in, пины, карта модулей, wire/HTTP-контракты, pending hardware checks |
| `ESP32_C6_STM32_TRANSPORT.md` | Архитектура C6, framing, safety gates, чек-лист bring-up |
| `ROADMAP.md` | Большой стратегический план (фазы 0…N: крипто-ядро, codec, radio HAL, mesh, frontend) |
| `P0_EXECUTION_PLAN.md` | 12-недельный P0-A инкремент, гейты G1–G4, DoD, метрики, риски |
| `frontend_roadmap.md` | План развития UI и минимальный Device API |
| `design/*` | Ранние/аспирационные предложения (identity, устройства, меню, «концепт») — **не реализовано** |
| `presentation_brief.md`, `PRESENTATION_*_RU.md`, `StealthMesh.pptx` | Материалы презентации (часть не закоммичена) |

---

## 11. Наблюдения и замечания по коду

1. **C6: транспорт инициализируется, но не используется.** После `begin()` `app_main` выходит,
   задачи для `poll()`/обработки кадров нет. Нужна FreeRTOS-задача/цикл.
2. **C6: потеря байтов в `poll()`.** Если в одной пачке 128 байт после готового кадра есть ещё
   данные, они отбрасываются (ограничение задокументировано в `ESP32_C6_STM32_TRANSPORT.md`).
3. **Дублирование Kconfig.** `STEALTHMESH_ENABLE_LEGACY` объявлен и в `Kconfig`, и в
   `Kconfig.projbuild` с разными меню/подсказками. Стоит оставить одно определение.
4. **Отсутствие OLED** определяется косвенно: `display_ok` ставится в `true`, а сбрасывается
   callback'ом I2C при первой неудачной передаче в `u8g2_InitDisplay`. Логика корректна, но на
   железе не проверена.
5. **Legacy-криптография** — заведомо небезопасна (см. 6.4); проект это честно декларирует.
6. **Пир определяется только строковой меткой** `sender == peer` — метки подделываемы.
7. **Mesh отсутствует**: нет TTL, маршрутизации, дедупликации, store-and-forward, очереди.
8. **Не подтверждено на железе**: ни C3-плата, ни C6-распиновка, ни двухузловой радиообмен.
9. **`dependencies.lock`** по документации должен быть закоммичен после первого успешного
   разрешения зависимостей — в репозитории его пока нет.
10. **Лицензия не выбрана** — все права защищены по умолчанию.

---

## 12. Сквозной сценарий (legacy, два узла)

```text
Пользователь (браузер) ─Wi-Fi─► Узел A (192.168.4.1)
   POST /hnd to=Device_B ──► legacy::rekey ──► E32 ──H1──► Узел B
                                              ◄──H2──  (оба получают session key)
   POST /send to=Device_B msg=… ──► AES-CBC(session) ──M──► Узел B
                                                       B: decrypt → лог/OLED/звук
                                              ◄──K──   (через ~200 мс)
   GET /upd (каждую секунду) ◄── лог: "Unverified ACK received; NOT delivery proof"
```

## 13. Итог

Репозиторий — аккуратно оформленная **Phase 0**: воспроизводимая нативная сборка, жёсткие
compile-time предохранители, ограниченные парсеры с host-тестами, CI и честная документация
ограничений. Функционально это P2P-чат через E32 в лабораторном режиме и заготовка
двухканального UART-транспорта к STM32 на ESP32-C6. Следующие ключевые шаги (по `ROADMAP` и
`P0_EXECUTION_PLAN`): подтверждение железа и CI, замена криптографии на аутентифицированную
(AEAD, nonce, replay-защита), версионированный codec, Device API и только потом — mesh.
