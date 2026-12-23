---
title: cyber-link 433 — Backend и Frontend Roadmap
aliases:
  - cyber-link 433 Roadmap
  - План развития cyber-link 433
  - Backend Frontend Roadmap
tags:
  - cyber-link-433
  - roadmap
  - backend
  - frontend
  - firmware
  - mesh-network
  - material-design-3
  - obsidian
status: proposed
version: 1.0
created: 2026-09-18
updated: 2026-09-18
priority: P0
---

# cyber-link 433 — план развития Backend и Frontend

> [!summary] Цель документа
> Довести cyber-link 433 от текущего прототипа до полноценных mesh-платформы и клиентской экосистемы, сопоставимых с Meshtastic по базовым возможностям и превосходящих её по понятности интерфейса, проверяемости, надёжности и инструментам управления.

> [!warning] Текущий статус
> Сейчас cyber-link 433 — прототип с модульной native ESP-IDF прошивкой и отдельным UI mockup. Сборка нового порта и hardware ещё требуют подтверждения. Документы проекта описывают X25519, Ed25519, Elligator, Sphinx, DTN, группы и защищённое хранилище, но эти функции ещё не реализованы. Этот roadmap разделяет фактическую реализацию, план и неподтверждённые заявления.

> [!info] Исполнение P0
> Порядок работ, зависимости, владельцы по ролям и контрольные точки вынесены в [`P0_EXECUTION_PLAN.md`](P0_EXECUTION_PLAN.md). 12-недельный исследовательский инкремент из этого плана не заменяет полный release gate P0.

## Быстрая навигация

- [[#1. Стратегическая цель|Стратегическая цель]]
- [[#2. Текущее состояние|Текущее состояние]]
- [[#3. Целевая архитектура|Целевая архитектура]]
- [[#4. Принципы развития|Принципы]]
- [[#5. Backend и firmware roadmap|Backend roadmap]]
- [[#6. Frontend roadmap|Frontend roadmap]]
- [[#7. API и контракт между слоями|API-контракт]]
- [[#8. Тестирование и качество|Тестирование]]
- [[#9. Приоритеты|Приоритеты]]
- [[#10. План первых 30 дней|Первые 30 дней]]
- [[#11. Релизный план|Релизы]]
- [[#12. Критерии успеха|Критерии успеха]]
- [[#13. Definition of Done|Definition of Done]]
- [[#14. Связанные документы|Связанные документы]]

---

## 1. Стратегическая цель

cyber-link 433 должен стать не просто радиочатом, а открытой, надёжной и понятной платформой автономной связи.

### 1.1. Целевой продукт

```mermaid
flowchart TB
    Clients[Клиенты<br/>Android · iOS · Desktop · Web]
    SDK[Device API и SDK<br/>BLE · USB · Wi-Fi · Serial]
    Firmware[Firmware Services<br/>Identity · Crypto · Messaging · Routing · Storage · OTA]
    Radio[Radio HAL<br/>LoRa · SX126x · совместимые модули]
    Network[Mesh-сеть<br/>P2P · Relay · Store-and-forward · Gateway]
    Ops[Инструменты эксплуатации<br/>CLI · Fleet Management · Diagnostics]

    Clients --> SDK
    SDK --> Firmware
    Firmware --> Radio
    Radio --> Network
    SDK --> Ops
    Ops --> Firmware
```

### 1.2. Что означает «уровень Meshtastic»

Минимальный паритет требует:

- стабильной работы с поддерживаемыми радиомодулями;
- реальной mesh-маршрутизации;
- обнаружения узлов и ретрансляции;
- очередей и повторной передачи;
- личных сообщений и каналов;
- телеметрии и состояния устройств;
- Android-клиента;
- BLE/USB/Wi-Fi-подключения;
- обновления прошивки;
- понятной документации и API;
- воспроизводимой сборки и автоматических тестов.

### 1.3. Что должно быть лучше

cyber-link 433 не должен конкурировать только числом функций. Основные преимущества:

1. **Честная безопасность** — без неподтверждённых обещаний.
2. **Понятный UX** — пользователь понимает разницу между сохранением, передачей и доставкой.
3. **Надёжность** — очереди, восстановление после перезагрузки и предсказуемая маршрутизация.
4. **Проверяемость** — тестовые векторы, HIL, fuzzing и внешний аудит.
5. **Инструменты** — SDK, CLI, диагностика и fleet management.

---

## 2. Текущее состояние

### 2.1. Что существует

| Область | Текущее состояние | Оценка |
|---|---|---|
| Прошивка | Native ESP-IDF v5.4.1, модули в `firmware/src/`, без Arduino | Прототип, build/HIL pending |
| Web UI | Встроенный HTML/JS на ESP32 | Прототип |
| Радио | Прямой обмен через UART/E32 | Частично |
| Mesh routing | Не реализован | P0 |
| Crypto | Упрощённый DH и AES-CBC | Небезопасный прототип |
| Authentication | Полноценная аутентификация пакетов отсутствует | P0 |
| Replay protection | Не реализована | P0 |
| Storage | Версионированный NVS blob настроек, очереди и шифрования нет | Недостаточно |
| Device API | Набор HTTP endpoints без стабильного контракта | P0 |
| Android/iOS | Нет | P1 |
| Groups | Только UI-концепция | Не реализовано |
| OTA | Не реализовано | P1 |
| CI/build | ESP-IDF CMake/manifest и baseline CI; подтверждение firmware build, CI и hardware pending, см. PHASE0_BASELINE.md | P0 |

### 2.2. Текущие критичные ограничения

> [!danger] Нельзя масштабировать текущий прототип напрямую
> Исходный монолит заменён модулями hardware, protocol, legacy crypto/service и web. Это не делает legacy-протокол безопасным: перед mesh-функциями нужны стабильные интерфейсы, новый протокол и подтверждённые тесты.

Требуется устранить или заменить:

- маленькое пространство текущего DH;
- предсказуемый диапазон приватного значения;
- общий master secret в локальной конфигурации и credential-bearing binary;
- AES-CBC без полноценной аутентификации;
- XOR/CRC, используемый вместо криптографической целостности;
- отсутствие replay-защиты;
- отсутствие проверки подлинности узлов;
- необходимость fuzzing и review добавленных проверок длины и формата пакетов;
- отсутствие mesh-маршрутизации;
- отсутствие очереди с сохранением после перезагрузки;
- отсутствие полноценной авторизации web API и независимого browser security review;
- отсутствие integration/HIL-тестов (host/configuration и parser-тесты добавлены).

### 2.3. Фактическое и заявленное

| Возможность | В документации | В реализации | Решение |
|---|---:|---:|---|
| X25519 | Да | Нет | Реализовать после криптопроектирования |
| Ed25519 | Да | Нет | Реализовать вместе с identity |
| Elligator | Да | Нет | Не считать P0 |
| AES-256 AEAD | Нет, описан CBC | Нет | Перейти на AEAD |
| HMAC/аутентификация | Да | Нет | P0 |
| Mesh routing | Да | Нет | P0 |
| DTN/store-and-forward | Да | Нет | P1 |
| Группы | Да | Только mockup | P1 после протокола |
| SD encryption | Да | Нет | P1 |
| Duress wipe | Да | Не доказан | Не обещать до аудита |
| Mobile client | Нет полноценного | Нет | P1 |

---

## 3. Целевая архитектура

### 3.1. Слои

```mermaid
flowchart LR
    UI[UI слой<br/>Material 3]
    Domain[Domain слой<br/>Chats · Contacts · Network · Device]
    Data[Data слой<br/>Repositories · Cache · Mappers]
    API[Device API<br/>Events · Commands · Capabilities]
    Services[Firmware services<br/>Session · Message · Route · Storage]
    Protocol[Protocol layer<br/>Frame · Codec · Versioning]
    HAL[Radio HAL<br/>SX126x · E32 · Power]

    UI --> Domain --> Data --> API --> Services --> Protocol --> HAL
```

### 3.2. Структура firmware

```text
firmware/
├── app/
│   ├── app_main
│   ├── message_service
│   ├── contact_service
│   └── settings_service
├── crypto/
│   ├── identity
│   ├── session
│   ├── key_store
│   └── replay_guard
├── protocol/
│   ├── frame_codec
│   ├── message_codec
│   ├── control_codec
│   └── protocol_version
├── mesh/
│   ├── neighbor_table
│   ├── route_manager
│   ├── forwarding
│   ├── deduplication
│   └── acknowledgements
├── radio/
│   ├── radio_hal
│   ├── sx126x
│   ├── e32
│   └── power_profiles
├── storage/
│   ├── settings_store
│   ├── message_store
│   ├── queue_store
│   └── encrypted_storage
├── transport/
│   ├── ble
│   ├── usb
│   ├── wifi
│   └── serial
├── telemetry/
├── ota/
├── diagnostics/
└── tests/
```

### 3.3. Структура frontend

```text
frontend/
├── app/
│   ├── routing
│   ├── session
│   └── dependency_injection
├── domain/
│   ├── chat
│   ├── contacts
│   ├── groups
│   ├── network
│   ├── device
│   └── security
├── data/
│   ├── device_api
│   ├── repositories
│   ├── cache
│   └── mappers
├── ui/
│   ├── design_system
│   ├── components
│   ├── screens
│   └── accessibility
├── testing/
│   ├── mocks
│   ├── fixtures
│   └── contract_tests
└── docs/
```

### 3.4. Целевой цикл данных

```text
UI
  ↓ command
ViewModel / Controller
  ↓ domain action
Repository
  ↓ API command
Device API
  ↓ firmware service
Protocol / Radio
  ↓ event
Device API → Repository → State Store → UI
```

Frontend не должен подключаться напрямую к внутренним HTTP endpoint-ам и самостоятельно угадывать значения статусов.

---

## 4. Принципы развития

### 4.1. Сначала доказуемая основа

Порядок разработки:

```text
Сборка
→ архитектура
→ криптография
→ протокол
→ радио HAL
→ P2P
→ mesh routing
→ очереди
→ Device API
→ Frontend MVP
→ контакты
→ группы
→ OTA
→ мобильные клиенты
→ fleet management
→ аудит
```

### 4.2. Неизменяемые правила

- UI не показывает функцию, которой нет в backend.
- «Сохранено» не называется «доставлено».
- Случайный IV не считается replay-защитой.
- CRC не считается аутентификацией.
- Шифрование без проверки подлинности не считается защищённым транспортом.
- Любая криптография использует стандартные проверяемые примитивы.
- Каждый протокол имеет версию и capability negotiation.
- Каждая функция получает тест, API-событие и UX-состояние.
- Нельзя добавлять группы до определения модели ключей и удаления участника.
- Нельзя выпускать OTA без подписи, rollback и защиты от downgrade.

### 4.3. Что не делать

- Не расширять бесконечно legacy-сервис; развивать выделенные модули и проверяемые интерфейсы.
- Не строить первую версию вокруг красивой карты сети.
- Не начинать с Elligator или polymorphic packets до базовой аутентификации.
- Не делать web UI единственным клиентом.
- Не обещать абсолютную анонимность или «невозможность обнаружения».
- Не использовать таймеры в mockup для имитации доставки.
- Не скрывать неподтверждённые функции за иконкой замка.

---

## 5. Backend и firmware roadmap

### Phase 0 — аудит и воспроизводимая сборка

**Цель:** понять фактическое состояние и создать базу для безопасной разработки.

#### Задачи

- [ ] Подтвердить целевую аппаратную платформу.
- [ ] Решить вопрос `ESP32-C6 + SX1262` против текущего варианта.
- [ ] Подтвердить pinout, питание и радиомодуль.
- [x] Создать native ESP-IDF проект без Arduino layer (чистая сборка ещё не подтверждена).
- [x] Зафиксировать версию SDK и поставляемого с ним toolchain (ESP-IDF v5.4.1).
- [x] Создать сборочные профили `dev`, `staging`, `release`.
- [x] Настроить CI для build и unit-тестов (workflow добавлен; remote green pending).
- [x] Убрать ключи, пароли и секреты из отслеживаемых исходников (история требует отдельной очистки).
- [x] Составить inventory функций `implemented / partial / planned / unverified` (PROJECT_STATUS.md).
- [x] Создать baseline firmware (три профиля добавлены; локально ESP-IDF не установлен).
- [x] Зафиксировать текущие API и форматы ответов (PHASE0_BASELINE.md, legacy API).

Состояние реализации и проверки: [`PHASE0_BASELINE.md`](PHASE0_BASELINE.md).
CI workflow добавлен, но его успешный удалённый запуск и hardware smoke-test пока
не подтверждены. Предварительный compile target не закрывает выбор аппаратной платформы.

#### Результат

- сборка одной командой;
- инструкция для нового разработчика;
- автоматическая проверка pull request;
- карта hardware-компонентов;
- список технического долга;
- smoke-тест запуска устройства.

#### Критерий выхода

Новый разработчик собирает прошивку на чистой машине и запускает её на целевой плате по документации.

---

### Phase 1 — криптографическое ядро и identity

**Цель:** заменить небезопасный прототипный обмен на проверяемую модель.

#### Целевая криптографическая модель

Для identity и подписей:

- Ed25519 или другой согласованный стандартный алгоритм;
- защищённое хранение identity key;
- публичный identity key для QR и pairing;
- отзыв и замена ключа;
- короткий код для личной проверки.

Для согласования сессии:

- X25519;
- ephemeral keys;
- аутентифицированное рукопожатие;
- HKDF;
- session ID;
- версия ключевого материала;
- корректное уничтожение временных ключей.

Для данных:

- AEAD: AES-GCM или ChaCha20-Poly1305;
- уникальный nonce;
- authentication tag;
- sequence number;
- replay window;
- аутентифицированные заголовки.

> [!danger] Запрет на собственную криптографию
> Не разрабатывать самостоятельно новый алгоритм «полиморфного шифрования», собственную схему маскировки или нестандартную замену MAC без внешнего криптографического аудита.

#### Задачи

- [ ] Описать модель угроз.
- [ ] Описать lifecycle identity key.
- [ ] Выбрать библиотеку стандартной криптографии.
- [ ] Реализовать key derivation.
- [ ] Реализовать authenticated handshake.
- [ ] Реализовать AEAD message protection.
- [ ] Реализовать replay protection.
- [ ] Реализовать key rotation.
- [ ] Реализовать contact verification.
- [ ] Добавить crypto test vectors.
- [ ] Добавить негативные тесты.
- [ ] Провести внешний review архитектуры.

#### Критерий выхода

- изменение ciphertext обнаруживается;
- изменение заголовка обнаруживается;
- повтор пакета отклоняется;
- MITM-сценарий не проходит без подмены доверенного ключа;
- рассинхронизация sequence number обрабатывается;
- временные ключи очищаются из памяти;
- формат ключей и версий документирован.

---

### Phase 2 — версия протокола и packet codec

**Цель:** создать расширяемый и строго валидируемый protocol layer.

#### Типы кадров

```text
HELLO
IDENTITY
KEY_INIT
KEY_REPLY
DATA
ACK
ROUTE_ADVERTISEMENT
ROUTE_REQUEST
ROUTE_REPLY
TELEMETRY
CONFIG
ADMIN
OTA
ERROR
```

#### Минимальные поля пакета

| Поле | Назначение |
|---|---|
| `version` | Версия протокола |
| `type` | Тип кадра |
| `source` | Источник |
| `destination` | Получатель или область broadcast |
| `message_id` | Уникальность сообщения |
| `session_id` | Контекст ключей |
| `sequence` | Порядок и replay-защита |
| `ttl` | Ограничение переходов |
| `flags` | Возможности и режимы |
| `length` | Длина полезной нагрузки |
| `ciphertext` | Зашифрованные данные |
| `auth_tag` | Проверка целостности и подлинности |
| `phy_crc` | Дополнительная проверка радиоканала |

#### Задачи

- [ ] Ввести versioned packet format.
- [ ] Ввести capability negotiation.
- [ ] Ввести строгую проверку длины.
- [ ] Ввести лимиты размера и TTL.
- [ ] Определить canonical encoding.
- [ ] Обработать неизвестные типы и флаги.
- [ ] Реализовать backward compatibility policy.
- [ ] Создать golden test vectors.
- [ ] Реализовать parser fuzzing.
- [ ] Написать property-based tests.

#### Критерий выхода

Повреждённый, слишком длинный, обрезанный или неизвестный критичный пакет отклоняется до передачи в бизнес-логику.

---

### Phase 3 — radio abstraction layer

**Цель:** отделить mesh-логику от конкретного радиочипа.

#### Задачи

- [ ] Создать единый `RadioHAL`.
- [ ] Реализовать драйвер SX126x.
- [ ] Сохранить E32 только как отдельный адаптер, если он остаётся в продукте.
- [ ] Реализовать TX/RX state machine.
- [ ] Реализовать CAD.
- [ ] Реализовать AUX/DIO interrupt.
- [ ] Реализовать таймауты и recovery.
- [ ] Реализовать RSSI/SNR.
- [ ] Реализовать региональные ограничения.
- [ ] Реализовать лимиты мощности.
- [ ] Реализовать deep sleep и wake-on-radio.
- [ ] Добавить watchdog для радиомодуля.
- [ ] Добавить тестовые radio profiles.

#### Профили устройств

| Класс | Назначение | Минимальная роль |
|---|---|---|
| S | Портативный терминал | Пользователь, ограниченное relay |
| P | Улучшенный узел | Relay и стабильная маршрутизация |
| B | Стационарный узел | Backbone, gateway, fleet target |

Каждый профиль должен иметь конкретные измеряемые характеристики: питание, мощность, чувствительность, память, storage и допустимые режимы.

#### Критерий выхода

- 24–72 часа непрерывного прогона;
- восстановление после зависания радио;
- работа при слабом сигнале;
- работа после потери питания;
- подтверждённые значения потребления;
- проверка региональных ограничений.

---

### Phase 4 — P2P transport и mesh routing

**Цель:** перейти от прямого обмена к реальной маршрутизируемой сети.

#### Базовые функции

- [ ] Discovery соседей.
- [ ] Node announcement.
- [ ] Таблица соседей.
- [ ] Метрика link quality.
- [ ] Route advertisement.
- [ ] Route request/reply.
- [ ] TTL.
- [ ] Sequence numbers.
- [ ] Duplicate suppression.
- [ ] Loop prevention.
- [ ] Route expiration.
- [ ] Route repair.
- [ ] Bounded flooding.
- [ ] Rate limiting.
- [ ] Congestion control.

#### Начальная стратегия маршрутизации

```text
destination
  ↓
route cache
  ↓
best known route
  ↓ при отсутствии
route discovery
  ↓ при необходимости
bounded flooding
```

Сначала реализуется простой проверяемый routing protocol. Onion routing и сложная анонимизация не должны опережать базовую надёжность сети.

#### Метрики маршрута

- RSSI;
- SNR;
- packet delivery ratio;
- число переходов;
- задержка;
- заряд узла;
- доступность узла;
- стоимость передачи;
- загрузка очереди.

#### Критерий выхода

Сеть из 3, 10, 50 и 100 узлов не создаёт routing loop, восстанавливает маршрут после отключения промежуточного узла и ограничивает broadcast-трафик.

---

### Phase 5 — надёжность, ACK и очереди

**Цель:** сделать систему полезной при плохой или прерывистой связи.

#### Задачи

- [ ] Локальная очередь сообщений.
- [ ] Сохранение очереди после reboot.
- [ ] Приоритеты.
- [ ] Retry policy.
- [ ] Exponential backoff.
- [ ] Дедупликация.
- [ ] Ограничение TTL сообщения.
- [ ] Ограничение размера очереди.
- [ ] Store-and-forward.
- [ ] Offline mode.
- [ ] Ручное удаление сообщения.
- [ ] Корректная ошибка переполнения.
- [ ] ACK с привязкой к `message_id` и `session_id`.

#### Статусы транспорта

```text
created
→ stored
→ queued
→ transmitted
→ relayed
→ delivered
→ read
```

Каждый переход должен подтверждаться событием. UI не имеет права самостоятельно превращать `stored` в `delivered`.

---

### Phase 6 — storage и device services

**Цель:** сделать устройство полноценной автономной платформой.

#### Слои хранения

```text
settings
identity
contacts
messages
queue
logs
telemetry
ota_images
```

#### Задачи

- [ ] Atomic writes.
- [ ] Journal или эквивалентная защита от повреждения.
- [ ] Восстановление после power loss.
- [ ] Версии схемы данных.
- [ ] Миграции.
- [ ] Контроль свободного места.
- [ ] Защищённое хранение секретов.
- [ ] Очистка временных данных.
- [ ] Безопасный экспорт диагностики.
- [ ] Тестирование повреждённого storage.

#### Критерий выхода

После резкого отключения питания система либо восстанавливает согласованное состояние, либо безопасно сообщает об ошибке без потери целостности очереди и ключевого материала.

---

### Phase 7 — Device API

**Цель:** отделить клиентские приложения от внутренней реализации firmware.

#### Команды API

- открыть сессию;
- завершить сессию;
- получить capability;
- получить состояние устройства;
- получить состояние радио;
- получить список чатов;
- создать сообщение;
- получить очередь;
- добавить контакт;
- проверить ключ;
- получить список узлов;
- получить telemetry;
- изменить конфигурацию;
- запустить диагностику;
- обновить прошивку;
- получить безопасный лог.

#### Транспорты

Приоритет:

1. USB/Serial;
2. BLE;
3. Wi-Fi;
4. локальный gateway;
5. MQTT/IP bridge как дополнительный режим.

#### Архитектура событий

```text
Device → event stream → client
```

Polling допускается только как fallback для старых устройств.

#### Критерий выхода

- API документирован;
- схема версий определена;
- capability negotiation работает;
- есть mock device;
- есть SDK или typed client;
- есть integration и contract tests.

---

### Phase 8 — OTA и fleet management

**Цель:** безопасно управлять множеством устройств.

#### OTA

- [ ] Подписанные образы.
- [ ] Проверка версии.
- [ ] A/B partitions.
- [ ] Rollback.
- [ ] Защита от downgrade.
- [ ] Staged rollout.
- [ ] Проверка целостности до установки.
- [ ] Восстановление после прерывания питания.

#### Fleet management

- [ ] Список устройств.
- [ ] Группы устройств.
- [ ] Роли операторов.
- [ ] Групповая конфигурация.
- [ ] Удалённая диагностика.
- [ ] Версия firmware.
- [ ] Статус батареи и связи.
- [ ] История изменений.
- [ ] Отзыв скомпрометированного устройства.
- [ ] Экспорт отчётов.

---

## 6. Frontend roadmap

### Frontend Phase 0 — единая модель состояния

До разработки экранов определить типы данных:

```text
NodeState
ConnectionState
MessageState
DeliveryState
ContactTrustState
QueueState
SessionState
StorageState
FirmwareUpdateState
```

Каждое состояние должно иметь:

- имя в API;
- описание;
- переходы;
- визуальное представление;
- сообщение пользователю;
- fallback при неизвестном значении.

---

### Frontend Phase 1 — MVP-клиент

**Цель:** понятный личный чат с честными статусами.

#### Экраны

- подключение к устройству;
- открытие и завершение сессии;
- список чатов;
- личный диалог;
- очередь;
- состояние сети;
- настройки темы;
- автоблокировка;
- безопасный logout.

#### Задачи

- [ ] Создать Material 3 design tokens.
- [ ] Создать navigation shell.
- [ ] Реализовать session state.
- [ ] Реализовать device connection state.
- [ ] Реализовать chat list.
- [ ] Реализовать message composer.
- [ ] Реализовать offline/online states.
- [ ] Реализовать empty/loading/error states.
- [ ] Реализовать accessibility baseline.
- [ ] Реализовать desktop layout.

#### Обязательные статусы сообщения

| Backend state | UI-текст |
|---|---|
| `draft` | Черновик |
| `stored` | Сохранено на устройстве |
| `queued` | В очереди |
| `transmitted` | Передано узлу |
| `relayed` | Передано через ретранслятор |
| `delivered` | Доставлено |
| `read` | Прочитано |
| `failed` | Не отправлено |

---

### Frontend Phase 2 — контакты и доверие

#### Функции

- [ ] Добавление по QR.
- [ ] Добавление по ID.
- [ ] Запросы на добавление.
- [ ] Сравнение короткого кода.
- [ ] Отпечаток ключа.
- [ ] Статус «ключ подтверждён лично».
- [ ] Обнаружение изменения ключа.
- [ ] Блокировка контакта.
- [ ] Локальная заметка.
- [ ] История доверия.

#### Важное различие

```text
Контакт добавлен
≠
Ключ подтверждён лично
```

Интерфейс не должен называть неподтверждённого пользователя «защищённым контактом».

---

### Frontend Phase 3 — mesh dashboard

#### Экран сети

- количество узлов;
- доступность маршрутов;
- качество связи;
- список соседей;
- активный маршрут;
- последние события;
- очередь;
- причины ошибок.

Сначала реализовать текстовый список и маршрут от A до B. Граф сети и карта добавляются после появления стабильных данных.

#### Экран диагностики

- радио;
- storage;
- battery;
- firmware;
- API;
- последний сбой;
- экспорт безопасного отчёта.

---

### Frontend Phase 4 — группы

#### Функции

- [ ] Создание группы.
- [ ] Приглашения.
- [ ] Участники.
- [ ] Роли.
- [ ] Групповые настройки.
- [ ] Ротация группового ключа.
- [ ] Исключение участника.
- [ ] Журнал событий.
- [ ] Статус синхронизации.

Группы выпускаются только после определения:

- модели хранения;
- ротации ключа;
- удаления участника;
- позднего подключения участника;
- восстановления после потери устройства;
- обработки компрометации одного участника.

---

### Frontend Phase 5 — управление устройством

- [ ] Батарея.
- [ ] Температура.
- [ ] Память.
- [ ] Энергопрофиль.
- [ ] Радиопрофили.
- [ ] Wi-Fi-сеанс.
- [ ] BLE/USB-соединение.
- [ ] Версия прошивки.
- [ ] Обновление.
- [ ] Rollback.
- [ ] Восстановление.
- [ ] Factory reset.
- [ ] Backup/restore конфигурации.

---

### Frontend Phase 6 — профессиональный кабинет

Для операторов сети:

- [ ] Все устройства.
- [ ] Фильтры и поиск.
- [ ] Карта покрытия.
- [ ] Состояние батарей.
- [ ] Версии firmware.
- [ ] Offline-узлы.
- [ ] Журнал событий.
- [ ] Массовая конфигурация.
- [ ] Группы устройств.
- [ ] Роли и права.
- [ ] Экспорт CSV/JSON.
- [ ] Webhook/API.
- [ ] Уведомления.

Профессиональный кабинет не должен усложнять приложение обычного пользователя.

---

## 7. API и контракт между слоями

### 7.1. Базовые события

| Event | Значение |
|---|---|
| `session.opened` | Сессия открыта |
| `session.expired` | Сессия истекла |
| `device.connected` | Устройство подключено |
| `radio.state_changed` | Изменилось состояние радио |
| `node.discovered` | Найден узел |
| `route.changed` | Изменился маршрут |
| `message.created` | Сообщение создано |
| `message.queued` | Сообщение помещено в очередь |
| `message.transmitted` | Сообщение передано радио |
| `message.relayed` | Сообщение прошло через ретранслятор |
| `message.delivered` | Адресат подтвердил доставку |
| `message.failed` | Передача завершилась ошибкой |
| `contact.key_changed` | Изменился ключ контакта |
| `storage.warning` | Проблема с хранилищем |
| `firmware.update_progress` | Идёт OTA |

### 7.2. Требования к контракту

- [ ] Версионирование schema.
- [ ] Явные типы данных.
- [ ] Correlation ID.
- [ ] Idempotency key для повторных команд.
- [ ] Capability negotiation.
- [ ] Ошибки с кодом, причиной и следующим действием.
- [ ] События не теряются при кратком disconnect.
- [ ] Секреты не попадают в диагностические ответы.
- [ ] Неизвестные поля игнорируются безопасно.
- [ ] Неизвестные критичные версии отклоняются.

### 7.3. Пример ошибки API

```json
{
  "error": {
    "code": "ROUTE_UNAVAILABLE",
    "message": "Адресат сейчас недоступен",
    "retryable": true,
    "data_preserved": true,
    "next_action": "OPEN_QUEUE"
  }
}
```

---

## 8. Тестирование и качество

### 8.1. Firmware tests

- [ ] Unit-тесты.
- [ ] Parser fuzzing.
- [ ] Property-based tests.
- [ ] Crypto test vectors.
- [ ] Replay tests.
- [ ] Routing tests.
- [ ] Queue tests.
- [ ] Power-loss tests.
- [ ] Watchdog tests.
- [ ] Memory leak tests.
- [ ] Race-condition tests.

### 8.2. Hardware-in-the-loop

```mermaid
flowchart LR
    A[Node A] --- B[Node B]
    B --- C[Node C]
    Power[Power control] --> A
    Power --> B
    Power --> C
    Attenuator[Attenuator / controlled RF] -.-> A
    Attenuator -.-> B
    Attenuator -.-> C
```

Тестировать:

- прямой маршрут;
- два перехода;
- исчезновение B;
- слабый сигнал;
- потерю питания;
- переполнение очереди;
- перезагрузку;
- смену конфигурации;
- OTA rollback.

### 8.3. Frontend tests

- [ ] Unit.
- [ ] Component.
- [ ] Integration.
- [ ] API contract.
- [ ] Accessibility.
- [ ] Visual regression.
- [ ] Offline.
- [ ] Reconnect.
- [ ] Session expiry.
- [ ] Corrupted response.
- [ ] Slow device.
- [ ] Multiple clients.

### 8.4. Security testing

- [ ] XSS.
- [ ] CSRF.
- [ ] Authentication bypass.
- [ ] Replay.
- [ ] MITM.
- [ ] Malformed packets.
- [ ] Oversized payloads.
- [ ] Downgrade.
- [ ] OTA tampering.
- [ ] Storage extraction.
- [ ] Key rotation.
- [ ] Log leakage.
- [ ] Secrets in browser storage.
- [ ] Secrets in debug logs.

### 8.5. Field testing

Проверить:

- городскую застройку;
- лес;
- пересечённую местность;
- помещение;
- плохое питание;
- разные антенны;
- разные уровни загрузки сети;
- высокую плотность узлов;
- помехи и временную потерю маршрута.

Измерять, а не заявлять:

- дальность;
- packet delivery ratio;
- среднюю задержку;
- время восстановления маршрута;
- расход энергии;
- размер очереди;
- процент успешных OTA.

---

## 9. Приоритеты

Исполнимый порядок и критерии выхода для перечисленных ниже blockers определены в [`P0_EXECUTION_PLAN.md`](P0_EXECUTION_PLAN.md).

### P0 — блокирует выпуск

- [ ] Воспроизводимая сборка.
- [ ] Новая криптографическая модель.
- [ ] Аутентифицированные пакеты.
- [ ] Replay-защита.
- [ ] Строгий parser.
- [ ] Базовая маршрутизация.
- [ ] Очередь.
- [ ] Device API.
- [ ] Реальные статусы доставки.
- [ ] XSS/CSRF-защита.
- [ ] Безопасная авторизация.
- [ ] Автоматические тесты.
- [ ] OTA rollback.

### P1 — конкурентоспособность

- [ ] Android-клиент.
- [ ] BLE и USB.
- [ ] QR-подключение.
- [ ] Группы.
- [ ] Телеметрия.
- [ ] Диагностика.
- [ ] Store-and-forward.
- [ ] Обновление прошивки.
- [ ] Несколько аппаратных профилей.
- [ ] Desktop/web dashboard.
- [ ] Публичная документация для разработчиков.

### P2 — преимущество над конкурентами

- [ ] iOS-клиент.
- [ ] Fleet management.
- [ ] SDK.
- [ ] Plugin API.
- [ ] Автоматизация.
- [ ] Расширенная визуализация сети.
- [ ] Улучшенное восстановление маршрутов.
- [ ] Мультирадио.
- [ ] Gateway federation.
- [ ] Масштабирование до сотен и тысяч узлов.

---

## 10. План первых 30 дней

### Неделя 1 — факты и границы

- [ ] Подтвердить железо.
- [ ] Определить основную плату.
- [ ] Подтвердить радиомодуль.
- [ ] Составить inventory функций.
- [ ] Заморозить неподтверждённые security claims.
- [ ] Добавить статусы `implemented / partial / planned / unverified`.

### Неделя 2 — сборка и интерфейсы

- [ ] Создать полноценный build project.
- [ ] Настроить CI.
- [ ] Выделить radio, crypto, protocol и storage interfaces.
- [ ] Описать Device API.
- [ ] Определить event model.
- [ ] Создать mock device.

### Неделя 3 — протокол

- [ ] Спроектировать packet format.
- [ ] Выбрать AEAD.
- [ ] Определить identity/session lifecycle.
- [ ] Написать test vectors.
- [ ] Начать parser и fuzz-тесты.

### Неделя 4 — минимальный вертикальный срез

- [ ] Реализовать безопасный P2P prototype.
- [ ] Создать базовый client shell.
- [ ] Отправить одно сообщение.
- [ ] Получить подтверждение доставки.
- [ ] Показать корректную ошибку.
- [ ] Написать integration test между двумя устройствами.

> [!success] Definition of the first vertical slice
> Два устройства устанавливают сессию, отправляют одно аутентифицированное сообщение, получают подтверждение, корректно отклоняют повтор и отображают одинаковый статус на клиенте.

---

## 11. Релизный план

Сроки ниже являются ориентиром для команды из 4–6 человек. При одном разработчике срок увеличивается.

### Release R0 — Foundation

**Результат:** собираемый проект и документированный baseline.

- build system;
- CI;
- hardware profile;
- архитектура модулей;
- API draft;
- mock device;
- отсутствие секретов в репозитории.

### Release R1 — Secure P2P

**Результат:** два устройства обмениваются аутентифицированными сообщениями.

- identity;
- handshake;
- AEAD;
- replay protection;
- packet versioning;
- message ACK;
- базовый web/client shell.

### Release R2 — Mesh MVP

**Результат:** сообщения проходят через промежуточные узлы.

- discovery;
- route table;
- forwarding;
- deduplication;
- TTL;
- route repair;
- queue;
- network dashboard.

### Release R3 — User Beta

**Результат:** пользовательский продукт для ограниченного тестирования.

- Android или первый мобильный клиент;
- BLE/USB;
- QR contacts;
- telemetry;
- store-and-forward;
- diagnostics;
- OTA beta;
- accessibility review.

### Release R4 — Groups and Operations

**Результат:** группы и управление несколькими устройствами.

- group protocol;
- key rotation;
- roles;
- fleet dashboard;
- staged OTA;
- audit logs;
- export and SDK basics.

### Release R5 — Production Hardening

**Результат:** подготовка к публичному production-релизу.

- внешний криптографический review;
- security audit;
- HIL regression;
- field measurements;
- rollback drills;
- incident response;
- vulnerability disclosure policy;
- актуальная документация.

### Ориентир по календарю

| Период | Основной результат |
|---|---|
| Месяцы 1–2 | Аудит, сборка, архитектура, API |
| Месяцы 3–4 | Криптография, identity, packet format |
| Месяцы 5–6 | Radio HAL, P2P, ACK, queue |
| Месяцы 7–9 | Mesh routing, telemetry, dashboard |
| Месяцы 10–12 | Группы, DTN, OTA, Android beta |
| Месяцы 13–18 | iOS, desktop, fleet, SDK, hardening |

---

## 12. Команда

### Минимальный состав

| Роль | Ответственность |
|---|---|
| Firmware/network engineer | Радио, mesh, питание, storage |
| Security/cryptography engineer | Identity, sessions, keys, audit |
| Frontend/mobile engineer | Клиенты, API integration, offline |
| Backend/platform engineer | Gateway, OTA, fleet, SDK, CI/CD |
| UX/UI designer | Material 3, accessibility, usability |
| QA/HIL engineer | Automation, hardware tests, regression |

### Минимальный вариант для маленькой команды

Если ресурсов мало, роли можно объединить:

1. firmware + network;
2. security + protocol;
3. frontend + UX;
4. QA + platform.

Но независимый security review всё равно должен быть внешним.

---

## 13. Критерии успеха

### 13.1. Технические

- [ ] 100 узлов в тестовом сценарии без routing loop.
- [ ] Восстановление маршрута после отключения узла.
- [ ] Сохранение очереди после перезагрузки.
- [ ] Подтверждённая защита от повторов.
- [ ] Успешный OTA rollback.
- [ ] Нет известных critical/high уязвимостей перед production.
- [ ] Повторяемая сборка.
- [ ] Автоматические regression-тесты.

### 13.2. Пользовательские

- [ ] Новый пользователь подключается без чтения технической документации.
- [ ] Пользователь понимает разницу между очередью и доставкой.
- [ ] Контакт добавляется за несколько понятных шагов.
- [ ] Состояние сети понятно без знания радиопротокола.
- [ ] Типичная ошибка имеет понятную инструкцию исправления.
- [ ] Demo не путается с реальной передачей.

### 13.3. Продуктовые

- [ ] Поддерживаются минимум два способа подключения к устройству.
- [ ] Есть Android-клиент.
- [ ] Есть полноценный web/desktop dashboard.
- [ ] Есть документированный API.
- [ ] Есть публичная developer documentation.
- [ ] Есть безопасная процедура обновления.
- [ ] Есть security policy и процесс раскрытия уязвимостей.

---

## 14. Definition of Done

### Для backend-функции

- [ ] Есть интерфейс и описание ответственности модуля.
- [ ] Есть versioned API или protocol contract.
- [ ] Есть unit-тесты.
- [ ] Есть негативные тесты.
- [ ] Есть обработка таймаутов и отказов.
- [ ] Есть ограничения размера и ресурсов.
- [ ] Есть логирование без секретов.
- [ ] Есть документация для frontend.
- [ ] Есть migration/compatibility plan.
- [ ] Есть аппаратный или интеграционный тест, если функция зависит от hardware.

### Для frontend-функции

- [ ] Есть обычное состояние.
- [ ] Есть loading.
- [ ] Есть empty.
- [ ] Есть offline.
- [ ] Есть error.
- [ ] Есть disabled.
- [ ] Есть focus и keyboard states.
- [ ] Статус соответствует backend event.
- [ ] Нет фиктивной успешной доставки.
- [ ] Проверены длинные имена, ID и сообщения.
- [ ] Есть mobile и desktop layout.
- [ ] Пройдена accessibility-проверка.

### Для релиза

- [ ] Все P0-задачи закрыты.
- [ ] CI зелёный.
- [ ] Регрессионные тесты пройдены.
- [ ] Документация обновлена.
- [ ] Security claims проверены по реализации.
- [ ] Обновление и rollback проверены.
- [ ] Сборка воспроизводима.
- [ ] Есть план отката.
- [ ] Есть known issues.

---

## 15. Необходимые решения до начала Phase 1

Эти вопросы нельзя оставлять неявными:

- [ ] Какая плата является основной production-платформой?
- [ ] Какой радиомодуль является базовым?
- [ ] Нужна ли совместимость с E32?
- [ ] Какие регионы и частотные планы поддерживаются?
- [ ] Какой первый клиент: Android, web или оба?
- [ ] Какой формат Device API выбрать?
- [ ] Какая библиотека криптографии используется?
- [ ] Как хранится identity key?
- [ ] Нужен ли локальный gateway?
- [ ] Какие данные допускается хранить на устройстве?
- [ ] Какой срок жизни сообщения?
- [ ] Как устроена модель групповых ключей?
- [ ] Что входит в MVP, а что исключается из первого релиза?

---

## 16. Финальная стратегия

```mermaid
flowchart TB
    Foundation[Foundation<br/>Build · CI · Hardware · Modules]
    Security[Security Core<br/>Identity · AEAD · Replay · Trust]
    Protocol[Protocol<br/>Versioning · Codec · Events]
    Transport[Transport<br/>Radio HAL · P2P · ACK]
    Mesh[Mesh<br/>Routing · Relay · Queue · DTN]
    Clients[Clients<br/>Web · Android · iOS · Desktop]
    Operations[Operations<br/>OTA · Fleet · SDK · Diagnostics]
    Audit[Hardening<br/>HIL · Field Tests · Audit]

    Foundation --> Security --> Protocol --> Transport --> Mesh --> Clients --> Operations --> Audit
```

> [!success] Главный критерий продукта
> Каждая функция должна иметь одновременно реализацию, API-контракт, автоматический тест, пользовательское состояние и актуальную документацию.

> [!quote] Главная формула cyber-link 433
> Сначала честные состояния и надёжная передача. Затем расширенные функции и визуализация. Безопасность подтверждается кодом и тестами, а не названием кнопки.

---

## 17. Связанные документы

- [README](../README.md)
- [[implementation_plan|План реализации]]
- [[technical_design|Технический дизайн]]
- [[packet_structure|Структура пакетов и криптография]]
- [[mesh_topology|Топология mesh-сети]]
- [[identity_spec|Идентичность и ключи]]
- [[devices|Спецификация устройств]]
- [[threat_model|Модель угроз]]
- [[material_design_3_ux_spec|UX/UI Material Design 3]]

### Файлы прототипа

- `firmware/src/main.cpp` — native ESP-IDF entry point; legacy-сервисы в соседних модулях.
- `frontend/mockups/index.html` — текущий UI-макет.

### Примечание по актуальности

Этот roadmap является планом развития, а не подтверждением реализации. После каждой завершённой фазы необходимо обновлять:

- этот файл;
- [[implementation_plan|implementation_plan.md]];
- [README.md](../README.md)
- API/protocol documentation;
- release notes;
- security claims.