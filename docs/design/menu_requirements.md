# StealthMesh — спецификация меню и требований интерфейса

> **Статус документа:** UX/product specification and UI mockup contract.  
> **Источник истины о реализации:** `docs/PROJECT_STATUS.md`.  
> **Важно:** этот документ описывает целевую модель интерфейса. Он не доказывает наличие соответствующей функции в текущей прошивке.

## 1. Назначение и границы

StealthMesh (в ранних документах также `cyber-link 433`) — прототип автономной P2P radio-link системы. Интерфейс проектируется как offline-first клиент для локального устройства и будущего Device API. HTML в `frontend/mockups/index.html` является демонстрацией интерфейса и не устанавливает защищённое соединение.

### 1.1. Статусы возможностей

| Статус | Значение | Правило в UI |
|---|---|---|
| `Prototype` | Есть частичная экспериментальная реализация | Показывать ограничение и источник данных |
| `Partial` | Работает только часть сценария | Не называть production-ready |
| `Planned` | Есть в roadmap, но реализации нет | Показывать как planned/disabled |
| `Unsafe` | Реализация не соответствует security-требованиям | Показывать warning, не обещать защиту |
| `Demo` | Только локальная демонстрация | Маркировать `Demo data` |
| `Unavailable` | Нет capability или соединения | Объяснять recovery action |

На текущем этапе firmware, mesh routing, authenticated identity, secure storage, production-grade encryption, duress wipe и Device API нельзя считать реализованными.

### 1.2. Нормализация состояний

UI не имеет права превращать одно состояние в другое без события API.

**Сообщение:** `Draft → Stored → Queued → Transmitted → Relayed → Delivered → Read`. Ошибочные ветки: `Failed`, `Expired`, `Unknown`. `Saved`/`Stored` означает только локальное сохранение, а не доставку.

**Сеть:** `Online`, `Degraded`, `Offline`, `Stale`, `No capability data`.

**Данные:** `Loading`, `Empty`, `Success`, `Error`, `Unavailable`, `Demo`.

Любое неизвестное enum-значение отображается безопасным fallback: `Unknown state`.

## 2. Информационная архитектура и навигация

### 2.1. Адаптивная модель

- Телефон: нижняя навигация из четырёх разделов — **Chats, Network, Device, Settings**.
- Планшет/desktop: navigation rail с иконкой и label; при расширении — navigation drawer.
- Верхняя app bar содержит название экрана, connection/status badge, поиск и primary action.
- Мобильные touch targets — не менее 44×44 px; порядок фокуса соответствует визуальному.
- При `prefers-reduced-motion: reduce` переходы и декоративная анимация отключаются.

### 2.2. Глобальные элементы

| Элемент | Требование |
|---|---|
| Connection banner | Всегда показывает `UI mockup`, `Demo data` и отсутствие Device API |
| Status badge | Цвет не является единственным способом передачи состояния: нужен текст/иконка |
| Search | Имеет label, clear action и empty result state |
| Dialog | Focus management, Escape/backdrop close, понятные Cancel/Confirm labels |
| Snackbar | `aria-live="polite"`, не скрывает critical error, действие Undo/Retry где возможно |
| Destructive action | Отдельное подтверждение, последствия и recovery/irreversibility text |

## 3. Главное меню

### 3.1. Chats

**Назначение:** личные и групповые диалоги и локальная очередь сообщений.

**Подменю и действия:**

- `All conversations` — direct/group диалоги, unread count и последний известный статус;
- `Unread`, `Queued`, `Saved on device`, `Failed`, `Archived`;
- поиск по имени, node ID, тексту и delivery status;
- фильтры `Direct`, `Group`, `Offline`, `Verified`, `Unverified`;
- `New message`, `New group`, add participant, contact card;
- retry/cancel message, local delete, clear local buffer, diagnostic export;
- просмотр message route и delivery event.

**Экран диалога:** composer, draft, offline queue explanation, message context menu, timestamp, sender, status label и event details. Нельзя показывать `Delivered` для только локально сохранённого сообщения.

**API contract:** `listConversations`, `createMessage`, `cancelMessage`, `retryMessage`, `getMessageStatus`, `getRouteForMessage`; events `message.changed`, `queue.changed`.

**States:** loading list, empty conversations, no search results, offline, stale, failed send, queued success, unavailable route и demo data.

### 3.2. Network

**Назначение:** наблюдение и управление mesh network будущего Device API.

**Подменю:**

- `Overview` — network state, neighbors, active routes, queue;
- `Peers` — node ID, role, hop distance, RSSI, SNR, last seen, queue depth;
- `Routes` — active/expired routes, age, hops и route reason;
- `Topology` — связь узлов без заявления о географической точности;
- `Queue` — transport jobs и ожидающие сообщения;
- `Diagnostics` — ping, radio test, route discovery, bounded repair;
- `Events` — фильтруемый журнал.

**Действия:** peer card, ping, route discovery, refresh snapshot, export diagnostic report, block relay/local route exclusion, force route только с предупреждением о риске.

**API contract:** `listPeers`, `getPeer`, `pingPeer`, `discoverRoute`, `forceRoute`, `getQueue`, `getEvents`, `runDiagnostics`, `exportDiagnostics`; events `peer.changed`, `route.changed`, `queue.changed`, `diagnostic.updated`.

**States:** `Online`, `Degraded`, `Offline`, `Stale`, `No capability data`. В текущем прототипе mesh routing и relay не реализованы — controls должны быть `Planned`/`Unavailable`.

### 3.3. Device

**Назначение:** состояние и управление локальным устройством.

| Экран | Требования |
|---|---|
| Status | node ID, class S/P/B, firmware, uptime, battery, temperature, storage |
| Radio | module, profile, power, CAD, RX/TX, regional limits |
| Power | energy profile, deep sleep, wake-on-radio, timeouts |
| Storage | usage, messages, queue, logs, integrity-check result |
| Identity | public key, fingerprint, QR и hardware-backed key state |
| Contacts | trusted/pending/blocked nodes, revoke flow |
| Groups | membership, roles и group-key state |
| Logs | безопасный локальный event log без секретов |
| Capabilities | API/protocol version, supported commands и transport features |

Действия: local radio ping, self-test, timed UI transport, disable transport, export diagnostics without secrets, display name change, preview/apply configuration, restart, stage firmware update.

**API contract:** `getDeviceState`, `getRadioState`, `getStorageState`, `getTelemetry`, `getCapabilities`, `getSettings`, `previewSettings`, `applySettings`, `runDiagnostics`, `exportDiagnostics`, `getFirmware`; events `node.changed`, `telemetry.updated`, `storage.changed`, `firmware.changed`.

### 3.4. Settings

- `Appearance`: theme, dynamic color, contrast, density, motion, accessibility;
- `Notifications`: sound, vibration, unread and emergency alerts;
- `Session`: auto-lock, timeout, transport timeout, revoke session;
- `Security`: lock PIN, duress configuration, key verification, privacy state;
- `Identity & Keys`: fingerprint, rotation, revoke, backup policy;
- `Contacts & Groups`: requests, trust, blocks, membership;
- `Network Policy`: relay, max hops, TTL, route preference, bandwidth;
- `Radio Profiles`: permitted power profiles and region configuration;
- `Storage Policy`: retention, auto-delete, queue limit, secure clear;
- `Firmware & Updates`: version, signature verification, staged update, rollback;
- `Diagnostics & Privacy`: collection, redaction, export;
- `About`: client/API/protocol version, licenses, support;
- `Danger zone`: local wipe, identity revoke, factory reset, emergency mode.

Каждое изменение, влияющее на keys/storage/firmware, сначала показывает preview diff, затем требует подтверждения. В текущем проекте secure session, wipe и cryptographic claims являются aspirational/unsafe и не должны выглядеть включёнными по умолчанию.

## 4. Identity, contacts и groups

### 4.1. First contact

1. Пользователь открывает `Add contact`.
2. Сканирует QR или вводит verification code.
3. Клиент показывает human-readable fingerprint и capabilities.
4. Пользователь явно подтверждает доверие.
5. Создаётся record `Pending`, `Verified` или `Revoked`.

Handshake сам по себе не означает verification. Verification должен быть связан с доверенным identity key. Revoke показывает затронутые chats/groups и требует подтверждения.

### 4.2. Groups

Создание, переименование, описание, добавление только verified participant, принятие/отклонение запроса, роли `owner/admin/member`, удаление участника и rotation group key. До реализации модели ключей group controls — `Planned`.

## 5. Безопасность и аварийные действия

- UI объясняет проверяемый факт, а не обещает «военный уровень», анонимность или невозможность обнаружения.
- Не использовать замок как доказательство безопасности.
- Не показывать `Verified`, если backend evidence отсутствует.
- Duress PIN, wipe, revoke identity и factory reset имеют отдельные dialogs, последствия и невозможность восстановления.
- `runWipeDryRun` и `commitWipe` должны быть отдельными командами.
- Emergency/neutral screen не должен утверждать, что данные действительно уничтожены, пока нет подтверждённого события `emergency.changed`.

## 6. Требования состояний и ошибок

Каждый экран обязан иметь `loading`, `empty`, `offline`, `stale`, `error`, `success`, `demo` и `unavailable` presentation. Ошибка содержит machine-readable code, человеческое описание, retryability и recovery action. Примеры: `ROUTE_UNAVAILABLE`, `SESSION_EXPIRED`, `CAPABILITY_MISSING`, `STORAGE_FULL`, `INVALID_STATE`.

Команды offline-first показывают локальный результат и sync state. Нельзя silently показывать success при отсутствии устройства или подтверждающего события.

## 7. Доступность и responsive requirements

- semantic landmarks, один `h1`, логичная heading hierarchy;
- keyboard navigation для navigation, tabs, chips, dialogs и menus;
- visible focus ring и достаточный contrast;
- `aria-current` для активного раздела, `aria-live` для snackbar/status;
- статус передаётся текстом, цвет — дополнительный канал;
- reduced motion и отсутствие обязательных hover-only действий;
- responsive layouts: 4-column desktop grid, 2-column tablet, 1-column phone;
- dialogs на телефоне превращаются в bottom sheet или занимают доступную ширину;
- не блокировать zoom и не использовать слишком мелкий текст.

## 8. Definition of Done

Экран готов, когда его query/commands/events описаны, реализованы все обязательные states, destructive actions имеют подтверждение, security claims имеют backend evidence, макет работает на телефоне и desktop, проверены клавиатура/screen reader/contrast/reduced motion и есть contract/unit tests для state transitions. Mock Device API и реальный Device API должны использовать одну versioned schema.