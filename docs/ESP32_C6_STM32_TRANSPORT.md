# ESP32-C6: два UART-канала к STM32

## Назначение

Документ описывает изолированный путь ESP32-C6 с двумя независимыми UART-каналами
к STM32. Существующий ESP32-C3/E32 legacy-путь не заменяется и не должен получать
зависимости от C6 transport.

Текущий код является программным каркасом и host-tested codec. Это **не подтверждение
распиновки платы**, не hardware bring-up и не окончательный wire protocol со стороны
STM32.

## Source isolation

Выбор target выполняется в корневом `CMakeLists.txt`:

```sh
# ESP32-C3: существующий legacy-compatible набор исходников
idf.py -B build/dev -DSTEALTHMESH_PROFILE=dev build

# ESP32-C6: только C6 entry point и STM32 transport
idf.py -B build/c6 -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build
```

Для `esp32c3` component собирает legacy-файлы `hardware.cpp`, `legacy.cpp`,
`legacy_crypto.cpp`, `web.cpp` и старый `protocol.cpp`.

Для `esp32c6` component собирает только:

- `main.cpp`;
- `stm32_protocol.cpp`;
- `stm32_transport.cpp`.

Таким образом, C6-ветка не зависит от E32, Wi-Fi/HTTP legacy service или старого
текстового radio protocol. Отдельный `Kconfig` содержит opt-in switch
`STEALTHMESH_C6_ENABLE_STM32_TRANSPORT`, выключенный по умолчанию.

## Runtime safety gates

Transport не должен включаться на физическом устройстве, пока не выполнены оба условия:

1. В конфигурации включён `STEALTHMESH_C6_ENABLE_STM32_TRANSPORT`.
2. В `firmware/config/hardware_profile_c6.h` подтверждён pinout:
   `STEALTHMESH_C6_PINOUT_CONFIRMED` изменён с `0` на `1` после проверки конкретной
   ревизии PCB, схемы и направления TXD/RXD.

При включённом transport и неподтверждённом pinout сборка намеренно останавливается
на compile-time ошибке:

```text
C6 STM32 transport requires verified board pinout
```

При безопасных defaults ESP32-C6 только выводит сообщение о том, что transport
отключён. UART driver не устанавливается.

## Распиновка

Переписка идёт по каналу A. GPIO16 освобождён: на нём загрузчик ESP32 печатает журнал.

| Канал | UART | ESP32-C6 TX | ESP32-C6 RX | Статус |
|---|---:|---:|---:|---|
| A | UART1 | GPIO18 | GPIO19 | рабочий |
| B | UART0 | GPIO20 | GPIO17 | не используется; эти выводы занимает энкодер |

Перед активацией необходимо подтвердить:

- точную маркировку и ревизию платы;
- соответствие физических header labels сигналам ESP32-C6;
- перекрёстное подключение `ESP TX -> STM32 RX` и `ESP RX -> STM32 TX`;
- общий GND и допустимые уровни напряжения;
- отсутствие конфликта GPIO с USB/JTAG, дисплеем, flash/PSRAM и другой периферией;
- baud rate, flow control и электрическую устойчивость линии.

Нельзя считать наличие этих `#define` доказательством правильности wiring.

## Transport API

`stm32_transport.h` предоставляет:

- `UartTransport` для одного UART;
- `DualTransport` для каналов `Channel::A` и `Channel::B`;
- `begin()` / `end()` для lifecycle;
- `send(const Frame&)` для bounded encoded frame;
- `poll(Frame&)` для non-blocking чтения;
- независимые `Decoder` и `rx_errors()` для каждого канала.

Инициализация второго UART выполняется только после успешной инициализации первого.
Если второй UART не запускается, первый удаляется и `begin()` возвращает ошибку.
Чтение использует zero-timeout polling и ограниченный локальный буфер.

## Предлагаемый framing

Формат в `stm32_protocol.h` пока является предложением для согласования со STM32:

```text
SOF       1 byte   0xA5
version   1 byte   0x01
node      1 byte   0x01 (A) или 0x02 (B)
type      1 byte   0x01 Data, 0x02 Ack, 0x03 Error
length    2 bytes  unsigned little-endian payload length
payload   0..256 bytes
CRC       2 bytes  CRC-16/CCITT, big-endian
```

CRC считается по полям `version`–`payload`, без `SOF` (полином `0x1021`,
начальное значение `0xFFFF`, без отражения и final XOR). Decoder проверяет версию,
node, type, длину и CRC, ограничивает максимальный размер кадра и сбрасывает состояние
после ошибки. Потоковый API допускает fragmented input и игнорирует байты до `SOF`.

Это framing не предоставляет аутентификацию, шифрование, replay protection или
гарантию доставки. Нельзя использовать его как production security protocol без
отдельного согласования формата, threat model и security review.

`poll()` возвращает по одному кадру за вызов и ждёт данные UART не дольше `wait_ms`.
Байты, прочитанные после готового кадра, сохраняет `FrameReader` и отдаёт при следующем
вызове; поток из нескольких кадров подряд и кадр, разрезанный на части, покрыты
host-тестами. Поверх транспорта работает минимальный чат двух узлов, см.
[`C6_CHAT_QUICKSTART_RU.md`](C6_CHAT_QUICKSTART_RU.md).

## Host-проверки

Тесты `tests/stm32_protocol_tests.cpp` проверяют:

- CRC и encode/decode;
- fragmented input;
- invalid version, node, type и payload length;
- invalid CRC;
- шум до кадра;
- восстановление после повреждённого кадра;
- границы payload 256 байт и отказ от 257 байт.

Запуск без ESP-IDF:

```sh
python tools/test_protocol.py --compiler g++
python -m unittest discover -s tests -v
python tools/test_build_config.py --compiler g++
python tools/check_secrets.py
git diff --check
```

## ESP-IDF/CI проверки

Локальная target-сборка требует ESP-IDF v5.4.1 и активного `IDF_PATH`:

```sh
idf.py -B build/dev -DSTEALTHMESH_PROFILE=dev build
idf.py -B build/c6 -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build
```

GitHub Actions содержит отдельный `c6-build` job на образе
`espressif/idf:v5.4.1`. Успешная host-компиляция не доказывает совместимость API
ESP-IDF и не заменяет CI/physical hardware validation.

## Что ещё нужно сделать

1. Получить схему и точную ревизию платы.
2. Подтвердить пары TXD/RXD и изменить `STEALTHMESH_C6_PINOUT_CONFIRMED` только после
   документированной проверки.
3. Согласовать с разработчиками STM32 version, node/type semantics, endianness,
   CRC parameters, timeout, flow control и error handling.
4. Выполнить отдельные ESP32-C3 и ESP32-C6 builds в ESP-IDF 5.4.1.
5. Провести loopback и двухканальный hardware test с ограничением тока и логированием
   фактических кадров.

До выполнения этих пунктов UART transport должен оставаться отключённым на плате.