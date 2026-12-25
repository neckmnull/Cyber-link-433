# StealthMesh Frontend Roadmap

## Назначение

Этот документ описывает целевой клиент StealthMesh для идеального продукта из
`docs/ROADMAP.md`. Он является продуктовой и UX-спецификацией перед реализацией
frontend и Device API.

Дизайн строится вокруг Material Design 3 Expressive. Текущий standalone UI mockup не
ограничивает целевую модель: все пункты ниже относятся к проектируемой системе,
а не утверждают, что они уже реализованы в firmware.

## Принципы продукта

- Клиент показывает только подтверждённое состояние устройства или явно помечает
  данные как `Unknown`, `Stale`, `Demo` или `Unavailable`.
- `Saved`, `Queued`, `Relayed`, `Delivered` и `Read` являются разными состояниями.
- Любое действие с ключами, хранением, прошивкой или удалением данных требует
  явного подтверждения и показывает последствия.
- Offline-first не означает silently-success: каждая команда имеет локальный
  результат и состояние синхронизации.
- Security UI объясняет проверяемый факт, а не обещает «военный уровень» или
  абсолютную анонимность.
- Интерфейс адаптируется к Class S, Class P и Class B через capability negotiation.

## Основная навигация

На телефоне используется нижняя навигация из четырёх разделов. На широком экране
она превращается в navigation rail или navigation drawer.

### 1. Chats

Назначение: переписка и управление сообщениями.

Пункты и действия:

- `All conversations` — все личные и групповые диалоги.
- `Unread` — непрочитанные диалоги.
- `Queued` — сообщения, ожидающие передачи.
- `Saved on device` — локально сохранённые, но ещё не доставленные сообщения.
- `Failed` — сообщения с ошибкой, истёкшим TTL или исчерпанными повторами.
- `Archived` — архивные диалоги.
- поиск по имени, node ID, тексту и статусу доставки;
- фильтр `Direct / Group / Offline / Verified / Unverified`;
- создание личного сообщения;
- создание группы;
- добавление участника в группу;
- открытие карточки контакта;
- экспорт выбранного сообщения в защищённый диагностический формат;
- удаление сообщения только локально или у себя и у участников, если протокол
  поддерживает это явно;
- очистка локального буфера диалога;
- повторная отправка сообщения;
- отмена сообщения из очереди;
- просмотр маршрута конкретного сообщения;
- просмотр события доставки и причины ошибки.

Экран диалога должен поддерживать состояния `Draft`, `Stored`, `Queued`,
`Transmitted`, `Relayed`, `Delivered`, `Read`, `Failed`, `Expired` и `Unknown`.

### 2. Network

Назначение: наблюдение и управление mesh-сетью.

Пункты и действия:

- `Overview` — состояние сети, число соседей, активные маршруты и очередь;
- `Peers` — список узлов с ролью, hop distance, RSSI, SNR, last seen и queue depth;
- `Routes` — активные и истёкшие маршруты;
- `Topology` — схема связности без обещания географической точности;
- `Queue` — сообщения и transport jobs, ожидающие передачи;
- `Diagnostics` — ping, radio test, route discovery и bounded route repair;
- `Events` — журнал сетевых событий с фильтрами;
- открыть карточку узла;
- проверить доступность узла;
- запросить route discovery;
- принудительно выбрать маршрут только с объяснением риска;
- заблокировать relay или исключить его из локального выбора маршрута;
- посмотреть packet delivery ratio, latency, RSSI, SNR, hops и route age;
- обновить topology snapshot;
- экспортировать диагностический отчёт.

Сеть должна явно показывать `Online`, `Degraded`, `Offline`, `Stale` и
`No capability data`.

### 3. Device

Назначение: управление локальным устройством и его измеряемым состоянием.

Пункты и действия:

- `Status` — node ID, class S/P/B, firmware, uptime, battery, temperature и storage;
- `Radio` — модуль, частотный профиль, мощность, CAD, RX/TX state и региональные
  ограничения;
- `Power` — профиль энергопотребления, deep sleep, wake-on-radio и таймауты;
- `Storage` — занятое место, очереди, сообщения, логи и состояние integrity check;
- `Identity` — public identity key, fingerprint, QR-код и статус hardware-backed key;
- `Contacts` — доверенные узлы, pending requests, blocked nodes и revoke flow;
- `Groups` — группы устройства и состояние group keys;
- `Logs` — безопасный локальный журнал;
- `Capabilities` — поддерживаемые команды, версии API и transport features;
- ping локального радио;
- запустить self-test;
- включить временный UI transport с явным таймером;
- выключить UI transport;
- экспортировать диагностический пакет без секретов;
- сменить display name;
- применить конфигурацию после preview diff;
- перезапустить устройство;
- подготовить обновление firmware.

### 4. Settings

Назначение: локальные настройки клиента, безопасности и управления устройством.

Пункты и действия:

- `Appearance` — тема, dynamic color, expressive contrast, density, motion и
  accessibility;
- `Notifications` — звуковые сигналы, vibration, unread и emergency alerts;
- `Session` — auto-lock, session timeout, transport timeout и revoke session;
- `Security` — lock PIN, duress configuration, key verification и privacy state;
- `Identity & Keys` — просмотр fingerprint, rotation, revoke и backup policy;
- `Contacts & Groups` — запросы, доверие, блокировки и group membership;
- `Network Policy` — relay participation, maximum hops, TTL, route preference и
  bandwidth limits;
- `Radio Profiles` — допустимые профили мощности и region configuration;
- `Storage Policy` — retention, auto-delete, queue limits и secure clear;
- `Firmware & Updates` — версия, подпись, staged update, rollback и downgrade
  protection;
- `Diagnostics & Privacy` — сбор диагностик, redaction и экспорт;
- `About` — версия клиента, API version, protocol version, licenses и support;
- `Danger zone` — wipe local data, revoke identity, factory reset и emergency
  mode, каждое с отдельным подтверждением.

## Контакты и identity flows

### First contact

1. Клиент открывает `Add contact`.
2. Пользователь сканирует QR или вводит короткий verification code.
3. Клиент показывает human-readable fingerprint и capabilities.
4. Пользователь подтверждает доверие.
5. Создаётся contact record с trust state `Pending`, `Verified` или `Revoked`.

Нельзя показывать `Verified` только потому, что handshake завершился. Verification
должен быть связан с доверенным identity key.

### Identity actions

- показать public key и fingerprint;
- показать QR для добавления;
- сравнить fingerprint вручную;
- пометить ключ как verified;
- отозвать контакт;
- заменить локальную identity только через подтверждённый destructive flow;
- показать, какие диалоги и группы затронет отзыв.

## Группы

- создать группу;
- изменить имя и описание;
- добавить участника по verified identity;
- принять или отклонить запрос;
- назначить роль owner/admin/member;
- удалить участника;
- rotate group key после удаления;
- показать, какие участники получили новый ключ;
- передать ownership;
- покинуть группу;
- распустить группу;
- показать недоступность функции, если protocol capability её не поддерживает.

## Emergency и duress

Emergency flow должен быть отдельным, коротким и понятным:

- настройка duress PIN с двойным вводом;
- проверка, что обычный PIN и duress PIN различаются;
- описание того, какие данные будут уничтожены;
- локальный dry-run без удаления секретов;
- подтверждение операции;
- отображение последнего подтверждённого wipe result;
- neutral screen только после события от устройства;
- отсутствие ложного сообщения об успехе при потере связи;
- tamper event для Class P/B;
- panic button только при наличии capability и hardware confirmation.

## OTA и fleet management

Для Class P/B и операторского режима нужны отдельные маршруты:

- список устройств;
- группы устройств;
- роли операторов;
- firmware inventory;
- проверка подписи образа;
- preview staged rollout;
- прогресс по каждому устройству;
- pause/resume rollout;
- rollback;
- защита от downgrade;
- история конфигурации;
- отзыв скомпрометированного устройства;
- экспорт отчёта.

## Унифицированные состояния

Frontend domain model должен содержать как минимум:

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
CapabilityState
DiagnosticState
```

Каждое состояние обязано иметь API-значение, human-readable label, цвет/иконку,
описание, допустимые переходы, recovery action и fallback для неизвестного
значения.

## Минимальный Device API

Команды:

- `openSession`, `closeSession`, `getCapabilities`;
- `getDeviceState`, `getRadioState`, `getStorageState`;
- `listConversations`, `createMessage`, `cancelMessage`, `retryMessage`;
- `getMessageStatus`, `getQueue`, `getRouteForMessage`;
- `listPeers`, `getPeer`, `pingPeer`, `discoverRoute`, `forceRoute`;
- `listContacts`, `startPairing`, `verifyContact`, `revokeContact`;
- `listGroups`, `createGroup`, `updateGroup`, `rotateGroupKey`;
- `getTelemetry`, `getEvents`, `runDiagnostics`, `exportDiagnostics`;
- `getSettings`, `previewSettings`, `applySettings`;
- `configureDuress`, `runWipeDryRun`, `commitWipe`;
- `getFirmware`, `verifyFirmware`, `stageFirmware`, `installFirmware`, `rollback`.

События:

- `session.changed`;
- `node.changed`;
- `peer.changed`;
- `route.changed`;
- `message.changed`;
- `queue.changed`;
- `contact.changed`;
- `group.changed`;
- `telemetry.updated`;
- `diagnostic.updated`;
- `storage.changed`;
- `firmware.changed`;
- `security.changed`;
- `emergency.changed`.

## Порядок реализации

### Этап 0 — UX foundation

- зафиксировать Material 3 Expressive tokens;
- создать компоненты navigation, app bar, cards, list items, chips, dialogs,
  sheets, text fields, banners и status indicators;
- описать accessibility, contrast, motion и responsive rules;
- добавить пустые, loading, offline, stale, error и demo states.

### Этап 1 — typed domain и mock device

- описать перечисленные state models;
- создать versioned API schemas;
- сделать mock device и event stream;
- реализовать navigation shell без hardware-зависимости;
- покрыть contract tests.

### Этап 2 — Chats и Device MVP

- список и экран диалога;
- локальные draft/stored/queued статусы;
- identity/contact verification;
- device status, capabilities и storage;
- session lock и no-store policy.

### Этап 3 — Network и диагностика

- peers, routes, queue и topology;
- ping, route discovery, route repair;
- RSSI/SNR, latency, hops и stale state;
- diagnostic export.

### Этап 4 — Groups, security и emergency

- group lifecycle и key rotation;
- security settings;
- duress flow, wipe result и neutral screen;
- revoke и recovery scenarios.

### Этап 5 — OTA и fleet

- firmware verification;
- staged rollout, rollback и downgrade protection;
- operator roles и audit history;
- Class P/B fleet views.

## Definition of Done для экрана

Экран считается готовым только когда:

- описаны его API query, commands и events;
- есть loading, empty, offline, stale, error и success states;
- все destructive actions имеют подтверждение и recovery text;
- каждый security claim имеет backend evidence;
- экран работает на телефоне и широком экране;
- доступность клавиатуры, screen reader, контраст и reduced motion проверены;
- есть unit/contract test для его state transitions;
- данные mock device и реального Device API используют одну схему.

## Следующий шаг

До реализации firmware или frontend необходимо утвердить этот список меню и
зафиксировать Material 3 Expressive component inventory в Figma. После утверждения
порядок работ: typed domain model, mock Device API, navigation shell, затем экраны
по этапам 2–5.