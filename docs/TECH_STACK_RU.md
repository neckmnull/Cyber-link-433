# StealthMesh — технический стек

Статусы: **используется** — есть в коде сейчас; **кандидат** — в коде, но не подтверждено
на железе; **план** — по [дорожной карте](ROADMAP_MINIMAL_RU.md).

## Аппаратная часть

Подробно для hardware-инженера — в [TECH_STACK_HW_RU.md](TECH_STACK_HW_RU.md).

| Компонент | Роль | Статус |
|---|---|---|
| ESP32-C3 | Основной MCU legacy-пути: радио, Wi-Fi AP, HTTP | кандидат (плата не подтверждена) |
| EBYTE E32, 433 МГц (LoRa, UART) | Радиоканал между узлами, UART 9600 8N1, пины M0/M1/AUX | кандидат |
| OLED SSD1306 128×64, I2C | Статус на устройстве | кандидат |
| Зуммер (LEDC), eco-переключатель | Звуковые уведомления, энергосбережение | кандидат |
| Waveshare ESP32-C6-LCD-1.47 | MCU второго пути | кандидат |
| 2× STM32 по UART (115200) | Внешние узлы/модули для ESP32-C6 | кандидат, протокол не согласован |

## Прошивка

| Технология | Где используется |
|---|---|
| C++17 | Весь код прошивки (`firmware/src`) |
| ESP-IDF **v5.4.1** (CMake, `idf.py`) | Сборка, драйверы UART/GPIO/I2C/LEDC, `esp_wifi`, `esp_http_server`, NVS |
| FreeRTOS | Задачи, задержки, mutex (входит в ESP-IDF) |
| mbedTLS | SHA-256, AES-256-CBC, base64 (сейчас); X25519 + AEAD (план) |
| u8g2 (по commit `12acfe1`) | Вывод на OLED |
| Kconfig / menuconfig | Opt-in переключатели legacy-режима и STM32-транспорта |
| Профили dev / staging / release | `config/sdkconfig.*`; release запрещает небезопасный режим |

## Протоколы

| Протокол | Статус |
|---|---|
| Текстовые радио-кадры `H1/H2/M/K` с XOR-checksum | используется (небезопасно) |
| Бинарный кадр ESP32-C6 ↔ STM32 с CRC-16/CCITT | кандидат |
| Версионированный пакет с `message_id` | план, спринт 2 |
| X25519 + ChaCha20-Poly1305 / AES-GCM, счётчик и replay-окно | план, спринт 3 |
| Device API (HTTP или BLE) | план, спринт 4 |

## Интерфейс

| Технология | Где используется |
|---|---|
| HTML / CSS / JavaScript без фреймворков | Макет `frontend/mockups/` и встроенная lab-страница прошивки |
| Figma | Дизайн интерфейса (`docs/design.figma`) |

## Тестирование и CI

| Инструмент | Назначение |
|---|---|
| Python 3.11 `unittest` | Проверки манифестов, конфигурации, веб-кода (`tests/test_phase0.py`) |
| g++ / clang++ | Host-тесты C++ кодеков (`tools/test_protocol.py`) и compile-time guard'ов (`tools/test_build_config.py`) |
| `tools/check_secrets.py` | Поиск ключей и `secrets.h` в отслеживаемых файлах |
| GitHub Actions + Docker `espressif/idf:v5.4.1` | Сборка C3-профилей, C6 и проверка запрета legacy в release |

## Инструменты команды

Git и GitHub (приватный репозиторий `neckmnull/StealthMesh`), ветки `feat/` `fix/` `docs/`
и pull request'ы по правилам [`CONTRIBUTING.md`](../CONTRIBUTING.md).
