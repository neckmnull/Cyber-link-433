# Прошивка STM32 для радиоплаты E22-400MBH-SC

Мост UART ↔ LoRa с выводом на OLED.

- Байты, пришедшие на USART1 платы, после паузы 5 мс уходят в эфир одним пакетом.
- Принятые пакеты выводятся обратно в USART1.
- На экране: частота, режим, счётчики пакетов в обе стороны, RSSI и SNR последнего пакета.
- По USB (виртуальный COM-порт) печатается по строке на каждый пакет.

| Параметр | Значение |
|---|---|
| UART | USART1, 115200 8N1: PA9 TX → CON2 контакт 7 (MCU_TXD), PA10 RX → CON2 контакт 6 (MCU_RXD) |
| Радио | 433,125 МГц, LoRa SF7, BW 125 кГц, CR 4/5, sync word 0x12 |
| Мощность | −5 дБм на чипе, по таблице EBYTE около 10 дБм на антенне |
| Экран | SSD1306 128×64 по I2C2 (PB10/PB11), как у EBYTE |

Подключение к ESP32-C6: GPIO16 (TX) → CON2-6 (MCU_RXD), GPIO17 (RX) → CON2-7 (MCU_TXD), GND → CON2-1.

## Сборка

Нужны [arm-none-eabi-gcc](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases) в `PATH`
и пример EBYTE для этой платы (`e22_400mbh_e22_400m30s.rar`), распакованный в `C:\stm32\e22_kit`.
Код EBYTE в репозиторий не копируется; путь меняется параметром `E22_KIT`.

```sh
cmake -S stm32 -B build/stm32 -G Ninja -DE22_KIT=C:/stm32/e22_kit/project
cmake --build build/stm32
```

Результат: `build/stm32/e22_bridge.elf` и `e22_bridge.bin`.

## Прошивка без ST-Link, через ESP32-C6

Так прошита первая плата. Встроенный загрузчик STM32 работает по USART1, то есть по тем же проводам, что идут к ESP32.

1. Прошейте в ESP32 переходник USB ↔ UART:
   `idf.py -C tools/esp_uart_bridge -B build/uart_bridge -p COM14 flash`
   (на Windows с кириллицей в профиле — из копии в `C:\esp\work`).
2. BOOT0 (ножка 44 STM32, на плате — площадка резистора 4,7 кОм рядом с ней) подайте на CON2-2 (3,3 В) и
   включите радиоплату. Windows покажет «неопознанное USB-устройство» — значит, работает загрузчик.
3. Сохраните стоковую прошивку и запишите новую:

   ```sh
   python tools/stm32_uart_flash.py COM14 --backup stock_backup.bin --write build/stm32/e22_bridge.bin
   ```

4. Снимите провод BOOT0 с 3,3 В и верните в ESP32 прошивку чата.

Стоковая прошивка возвращается той же командой с `--write stock_backup.bin`.

## Прошивка через ST-Link

ST-Link V2 подключается к разъёму CON2: 1 GND, 2 3.3V, 3 SWCLK, 4 SWDIO. OpenOCD уже есть в ESP-IDF:

```sh
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "program build/stm32/e22_bridge.elf verify reset exit"
```

Если OpenOCD пишет, что флеш защищён, значит, EBYTE закрыла чип от чтения. Снять защиту можно так:

```sh
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "init; reset halt; stm32f1x unlock 0; reset halt; exit"
```

> [!WARNING]
> Снятие защиты стирает весь флеш вместе со стоковой прошивкой, восстановить её не получится.
> После команды отключите питание платы и снова подключите, затем прошейте.
