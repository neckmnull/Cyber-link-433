# План Реализации (Implementation Roadmap)

## Статус Архитектуры
Архитектура **cyber-link 433** полностью сформирована и разделена на модули.

> [!NOTE]
> Это архивный план. Он описывает целевую архитектуру, а не текущее состояние.
> Актуальный статус находится в [`../PROJECT_STATUS.md`](../PROJECT_STATUS.md).

**Связанные документы**:
*   Technical Design — исходный отдельный файл отсутствует в переданном наборе.
*   [Devices & Hardware](devices.md) — целевые спецификации S/P/B.
*   Packet & Crypto — исходный отдельный файл отсутствует в переданном наборе.
*   Threat Model — исходный отдельный файл отсутствует в переданном наборе.

---

## Этапы Разработки (Phases)

### Phase 1: Crypto Core (Ядро Криптографии)
*Цель: Безопасный транспорт.*
1.  [ ] **Elligator 2**: Реализация преобразования точки Curve25519 в случайную строку.
2.  [ ] **AES-256-CBC**: Обертка над mbedtls/esp-crypto. Реализация `Encrypt-then-MAC`.
3.  [ ] **Polymorphic Engine**: Логика перемешивания полей пакета (Shuffling).

### Phase 2: Hardware Abstraction Layer (HAL)
*Цель: Драйверы железа и Стелс.*
1.  [ ] **Radio Driver (SX126x)**:
    *   CAD + AUX Wakeup (Deep Sleep logic).
    *   Dual Antenna support (Premium).
2.  [ ] **Secure Storage Driver**:
    *   SDMMC / SPI инициализация.
    *   **Transparent Encryption**: AES-256-XTS шифрование файлов на SD карте.
3.  [ ] **Power & Stealth Manager**:
    *   Логика полного отключения Wi-Fi.
    *   Режимы Standard/Ghost (переключение PHY).

### Phase 3: Mesh Networking (Сетевой уровень)
*Цель: Связность.*
1.  [ ] **Addressing**: Хэширование ID.
2.  [ ] **Routing Protocol**:
    *   Onion Unpacking (Sphinx).
    *   Метрика маршрута (Cost Metric).
    *   Резервный режим (S-S routing).
3.  [ ] **Reliability**: ACK System, Retransmission queue.

### Phase 4: User Interface (Web & App)
*Цель: Взаимодействие и безопасность пользователя.*
1.  [ ] **Secure Web Server (ESP-HTTPD)**:
    *   WPA3 SoftAP (Single Client).
    *   **Security Headers**: `CSP`, `No-Cache`, `No-Store`, `X-Frame-Options`.
    *   API для чата и настроек.
2.  **Frontend Application**:
    *   Single Page App (загружается в RAM).
    *   **Panic Button**: Очистка DOM и JS heap.
    *   Отсутствие `localStorage` (Ephemeral state).
3.  **Auth Logic**: PIN-код для доступа к сессии и расшифровки SD карты.

---

## Требуемые Ресурсы
*   ESP-IDF v5.x.
*   Hardware: ESP32-C6 + SX1262 + MicroSD Module.
