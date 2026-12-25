# Сборка и прошивка Cyber-link 433

![ESP-IDF 5.4.1](https://img.shields.io/badge/ESP--IDF-5.4.1-E7352C)
![ESP32-C6](https://img.shields.io/badge/target-ESP32--C6-0A7BBB)
![Windows · Linux · macOS](https://img.shields.io/badge/host-Windows%20·%20Linux%20·%20macOS-4C4C4C)

Путь от чистого компьютера до сообщения в консоли второй платы: установка ESP-IDF,
сборка, прошивка плат, проверки без железа.

> [!NOTE]
> Проверено на Windows 10 Pro с ESP-IDF 5.4.1 и Python 3.9.10. CI на GitHub собирает прошивку в Ubuntu 22.04,
> образ `espressif/idf:v5.4.1`. Установка на Linux и macOS описана по документации Espressif и здесь не
> проверялась.

## Содержание

- [Быстрый старт](#быстрый-старт)
- [Как устроена сборка](#как-устроена-сборка)
- [Что понадобится](#что-понадобится)
- [Установка ESP-IDF 5.4.1](#установка-esp-idf-541)
- [Исходники](#исходники)
- [Сборка](#сборка)
- [Прошивка и монитор](#прошивка-и-монитор)
- [Проверки без платы](#проверки-без-платы)
- [CI на GitHub](#ci-на-github)
- [Windows с кириллицей в имени пользователя](#windows-с-кириллицей-в-имени-пользователя)
- [Частые ошибки](#частые-ошибки)

## Быстрый старт

ESP-IDF 5.4.1 уже стоит и активирован. Из корня репозитория:

```sh
idf.py -B build/dev build
idf.py -B build/dev -p COM3 flash monitor
```

В мониторе появится `CHAT_READY`, на экране рация попросит создать PIN.

## Как устроена сборка

Прошивка одна, у неё два варианта:

| `-DSTEALTHMESH_PROFILE` | Датчик вскрытия | Оптимизация | Для чего |
|---|---|---|---|
| `dev` (по умолчанию) | только сообщает | отладочная | стол, рация без корпуса |
| `release` | стирает ключи | по размеру | собранная рация с датчиком |

`release` — имя варианта, а не признак готовности к эксплуатации. Ключ `-B` задаёт каталог сборки; там же лежит
свой `sdkconfig`, поэтому варианты собираются рядом. `-DSTEALTHMESH_ENCRYPT_STORAGE=ON` включает шифрование
хранилища ключей: **первый запуск такой прошивки необратимо меняет чип**.

```mermaid
flowchart LR
    src["firmware/src<br/>firmware/config"] --> build
    defaults["sdkconfig.defaults<br/>config/sdkconfig.dev"] --> cfg["build/dev/sdkconfig"] --> build["idf.py build<br/>CMake + Ninja"]
    build --> bins["bootloader.bin<br/>partition-table.bin<br/>stealthmesh.bin"]
    bins --> flash["idf.py flash<br/>esptool"]
    flash --> board(["ESP32-C6"])
```

## Что понадобится

**Железо**

| | Чат по проводам | Чат по радио |
|---|:---:|:---:|
| Waveshare ESP32-C6-LCD-1.47 | 2 | 2 |
| EBYTE E22-400MBH-SC с антенной на 433 МГц | — | 2 |
| Кабель USB-C с линиями данных | 2 | 4 |
| Провода Dupont | 3 | 6 |

> [!CAUTION]
> Не включайте радиоплату без антенны: передатчик на 30 дБм может выйти из строя.

**Программы**

| Что | Версия | Зачем |
|---|---|---|
| ESP-IDF | ровно 5.4.1 | сборка и прошивка; с другой версией CMake остановится |
| Python | 3.9 и новее, лучше 3.11 | ESP-IDF и тесты |
| Git | любая | исходники |
| g++ или clang++ | с C++20 | тесты на компьютере, для прошивки не нужен |
| Место на диске | около 5 ГБ | ESP-IDF 1,5 ГБ и инструменты 3,3 ГБ |

## Установка ESP-IDF 5.4.1

<details open>
<summary><b>Windows</b> — проверено</summary>

1. Поставьте [Python 3.11](https://www.python.org/downloads/windows/) с галочкой
   *Add python.exe to PATH* и [Git for Windows](https://git-scm.com/download/win).
2. Скачайте [esp-idf-v5.4.1.zip](https://github.com/espressif/esp-idf/releases/download/v5.4.1/esp-idf-v5.4.1.zip)
   (1,2 ГБ) и распакуйте в `C:\esp`, чтобы получилось `C:\esp\esp-idf-v5.4.1`.
   В пути только латиница и нет пробелов.
3. Откройте **PowerShell** (не Git Bash) и установите инструменты:

   ```powershell
   $env:IDF_TOOLS_PATH = 'C:\esp\.espressif'
   C:\esp\esp-idf-v5.4.1\install.ps1 'esp32c6'
   ```

4. В каждом новом окне PowerShell активируйте окружение:

   ```powershell
   $env:IDF_TOOLS_PATH = 'C:\esp\.espressif'
   . C:\esp\esp-idf-v5.4.1\export.ps1
   idf.py --version
   ```

   Последняя команда должна напечатать `ESP-IDF v5.4.1`. Суффикс `-dirty` у версии,
   установленной из архива, не мешает.

> [!WARNING]
> Если имя пользователя Windows написано кириллицей (`C:\Users\Иван`), шаги 3 и 4
> выполняйте через скрипт из раздела
> [Windows с кириллицей в имени пользователя](#windows-с-кириллицей-в-имени-пользователя).
> Без него падает ccache.

> [!TIP]
> Если PowerShell отказывается запускать `.ps1`, откройте окно командой
> `powershell -ExecutionPolicy Bypass`: политика изменится только для этого окна.

Вместо архива можно взять ESP-IDF Tools Installer от Espressif и выбрать в нём
версию 5.4.1. Этот путь здесь не проверялся.

</details>

<details>
<summary><b>Linux</b> — Ubuntu и Debian</summary>

```bash
sudo apt-get install -y git wget flex bison gperf python3 python3-pip python3-venv \
  cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0
mkdir -p ~/esp && cd ~/esp
git clone -b v5.4.1 --recursive --depth 1 --shallow-submodules \
  https://github.com/espressif/esp-idf.git esp-idf-v5.4.1
./esp-idf-v5.4.1/install.sh esp32c6
```

Активация в каждом новом терминале:

```bash
. ~/esp/esp-idf-v5.4.1/export.sh
```

Доступ к `/dev/ttyACM*` без sudo: `sudo usermod -aG dialout $USER`, затем выйти из
системы и войти снова.

</details>

<details>
<summary><b>macOS</b></summary>

```bash
brew install cmake ninja dfu-util ccache python3
mkdir -p ~/esp && cd ~/esp
git clone -b v5.4.1 --recursive --depth 1 --shallow-submodules \
  https://github.com/espressif/esp-idf.git esp-idf-v5.4.1
./esp-idf-v5.4.1/install.sh esp32c6
. ~/esp/esp-idf-v5.4.1/export.sh
```

</details>

<details>
<summary><b>Docker</b> — без установки ESP-IDF</summary>

Тот же образ, что в CI. Из корня репозитория:

```bash
docker run --rm -v "$PWD":/project -w /project espressif/idf:v5.4.1 \
  idf.py -B build/dev build
```

В PowerShell вместо `"$PWD":/project` пишите `"${PWD}:/project"`. Docker на Windows
и macOS не видит последовательные порты, поэтому прошивайте с хоста через esptool,
см. [Прошивка без ESP-IDF](#прошивка-без-esp-idf).

</details>

## Исходники

```sh
git clone https://github.com/neckmnull/Cyber-link-433.git
cd Cyber-link-433
```

На Windows с кириллицей в имени пользователя клонируйте в `C:\esp\work`, а не на
рабочий стол.

## Сборка

Все команды — из корня репозитория в окне с активированным ESP-IDF.

**1. Проще всего одним скриптом** (Windows): он собирает рацию, STM32 и переходник и кладёт
файлы в `dist/firmware`, а словари для карты microSD в `dist/sd` (отдельно: `python tools/make_word_book.py`):

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action build-all
```

**2. Вручную:**

```sh
idf.py -B build/dev build
idf.py -B build/release -DSTEALTHMESH_PROFILE=release build
```

Прошивка у всех раций одна: кто в паре первый, а кто второй, они решают сами по своим ключам. Различаются они номером,
который записывает рядом с прошивкой `build_and_flash_device.ps1 -Action flash`. `idf.py flash` номера не даёт: такая рация
возьмёт имя из четырёх случайных знаков, например `K7F3`, и случайный адрес. Чтобы дать номер вручную:

```sh
python tools/radio_number.py COM3 number.bin
python -m esptool --chip esp32c6 -p COM3 write_flash 0xf000 number.bin
```

Как соединить платы и проверить переписку — в
[C6_CHAT_QUICKSTART_RU.md](C6_CHAT_QUICKSTART_RU.md).

### Результат сборки

| Файл | Адрес во флеше | Что это |
|---|---|---|
| `build/dev/bootloader/bootloader.bin` | `0x0` | загрузчик |
| `build/dev/partition_table/partition-table.bin` | `0x8000` | таблица разделов |
| `number.bin` | `0xf000` | номер рации, у каждой свой; пишет `tools/radio_number.py` |
| `build/dev/stealthmesh.bin` | `0x10000` | программа рации, около 1,7 МБ |
| `build/dev/flash_args` | — | готовые параметры для esptool |

Полная пересборка: `idf.py -B build/dev fullclean`. 

## Прошивка и монитор

### Как найти порт

| ОС | Имя порта | Где посмотреть |
|---|---|---|
| Windows | `COM3` | Диспетчер устройств → Порты (COM и LPT) или `[System.IO.Ports.SerialPort]::GetPortNames()` |
| Linux | `/dev/ttyACM0` | `ls /dev/ttyACM*` |
| macOS | `/dev/cu.usbmodem…` | `ls /dev/cu.usbmodem*` |

Плата подключается к компьютеру через встроенный USB-Serial-JTAG ESP32-C6, отдельный
переходник не нужен. Если порт не появляется, смените кабель: многие USB-C кабели
только заряжают.

### Прошить и открыть монитор

```sh
idf.py -B build/dev -p COM3 flash monitor
```

| Клавиши | Действие в мониторе |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>]</kbd> | выйти |
| <kbd>Ctrl</kbd>+<kbd>T</kbd>, затем <kbd>Ctrl</kbd>+<kbd>R</kbd> | перезапустить плату |
| <kbd>Ctrl</kbd>+<kbd>T</kbd>, затем <kbd>Ctrl</kbd>+<kbd>H</kbd> | список всех команд |

> [!TIP]
> Если esptool пишет `Failed to connect` или долго висит на `Connecting...`, переведите
> плату в режим загрузки: зажмите **BOOT**, нажмите и отпустите **RESET**, отпустите
> **BOOT**. Затем повторите команду. Если после прошивки плата молчит, нажмите **RESET**.

### Прошивка без ESP-IDF

Готовую сборку можно прошить на компьютере, где есть только Python. Передайте
`bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `stealthmesh.bin`
и `flash_args`, сохранив вложенные каталоги, затем в каталоге сборки:

```sh
python -m pip install esptool
python -m esptool --chip esp32c6 -p COM3 -b 460800 --before default_reset --after hard_reset write_flash "@flash_args"
python -m serial.tools.miniterm COM3 115200
```

`miniterm` ставится вместе с esptool; выход из него тоже <kbd>Ctrl</kbd>+<kbd>]</kbd>.

## Проверки без платы

Тесты собирают настоящий код прошивки обычным компилятором компьютера и запускают
его. ESP-IDF для них не нужен.

```sh
python -m unittest discover -s tests -v
python tools/test_protocol.py
python tools/test_two_radios.py
python tools/test_regressions.py
python tools/test_on_board.py
python tools/check_secrets.py
git diff --check
```

| Команда | Что проверяет | Успех |
|---|---|---|
| `unittest` | настройки сборки, выводы платы, веб-страницу рации (нужен Node.js), скрипты прошивки, сверку документов с кодом | `OK` |
| `test_protocol.py` | шифрование, сопряжение, PIN, датчик, кадры, дальность, сжатие и словарь, группа, mesh, случайные входы | 12 программ, все строки `PASS` |
| `test_two_radios.py` | две полные рации: `chat_app.cpp`, `device_web.cpp` и прошивка радиоплаты вместе, около минуты | `Two complete radios: PASS` |
| `test_regressions.py` | возвращает каждую ошибку из [реестра](BUGS_RU.md), тест должен упасть; 10–15 минут | `… bugs are noticed when they come back` |
| `test_on_board.py` | быстрый старт целиком на [модели платы](../simulator/README_RU.md): питание, провода, ручка и два телефона; около минуты | `Quick start on the calculated boards: PASS` |
| `check_secrets.py` | что в Git нет ключей и `secrets.h` | `0 violation(s)` |
| `git diff --check` | пробелы в конце строк и маркеры конфликтов | пустой вывод |

По умолчанию скрипты ищут `g++`. Другой компилятор: `--compiler clang++` или полный
путь к нему. На Windows подойдёт [llvm-mingw](https://github.com/mstorsjo/llvm-mingw)
или MSYS2; проверено с Python 3.12 и g++ из llvm-mingw.

Сценарии двух раций можно запускать по одному: `python tools/test_two_radios.py duress`. Переменная
`SIM_TRACE=1` печатает каждый радиопакет, `SIM_SEED=5000` меняет случайные действия в `random_use`.
При падении стенд показывает экраны обеих раций.

## CI на GitHub

Workflow [`.github/workflows/firmware.yml`](../.github/workflows/firmware.yml)
запускается на каждый push и pull request:

```mermaid
flowchart LR
    push(["push / PR"]) --> host["host-tests<br/>тесты и проверка секретов"]
    push --> fw["firmware<br/>dev · release"]
```

Прошивку STM32 CI не собирает: нужен код EBYTE, публиковать его нельзя. Статус последних запусков:

```sh
gh run list --limit 5
```

## Windows с кириллицей в имени пользователя

| Симптом | Причина |
|---|---|
| ccache падает: `Cannot convert character sequence: Illegal byte sequence` | кириллица в `USERPROFILE` |
| `export.ps1` пишет, что не найден пакет `ruamel.yaml` | Python 3.9 и новые версии ruamel.yaml |
| `MSys/Mingw is not supported` | запуск из Git Bash |

Решение — держать всё на путях из латиницы и подменять переменные профиля только в
окне сборки. Сохраните скрипт как `C:\esp\idf-env.ps1`:

```powershell
# ESP-IDF 5.4.1 environment for this PowerShell window only.
# Usage: . C:\esp\idf-env.ps1
$esp = 'C:\esp'
$env:USERPROFILE = "$esp\home"
$env:HOME = "$esp\home"
$env:LOCALAPPDATA = "$esp\appdata\local"
$env:APPDATA = "$esp\appdata\roaming"
$env:TEMP = "$esp\tmp"
$env:TMP = "$esp\tmp"
$env:CCACHE_DIR = "$esp\ccache"
$env:IDF_COMPONENT_CACHE_PATH = "$esp\component-cache"
$env:IDF_TOOLS_PATH = "$esp\.espressif"
# ESP-IDF names its activation folder after the user; a Cyrillic name breaks it in cmd windows.
$env:USERNAME = 'esp'
New-Item -ItemType Directory -Force -Path $env:HOME, $env:LOCALAPPDATA, $env:APPDATA, $env:TEMP | Out-Null
if (Test-Path "$env:IDF_TOOLS_PATH\python_env") {
    . "$esp\esp-idf-v5.4.1\export.ps1"
} else {
    Write-Host "ESP-IDF tools are not installed yet: run $esp\esp-idf-v5.4.1\install.ps1 'esp32c6'"
}
```

Первая установка:

```powershell
. C:\esp\idf-env.ps1
C:\esp\esp-idf-v5.4.1\install.ps1 'esp32c6'
. C:\esp\idf-env.ps1
```

Дальше в каждом новом окне:

```powershell
. C:\esp\idf-env.ps1
cd C:\esp\work\Cyber-link-433
idf.py -B build/dev -p COM3 flash monitor
```

Точка с пробелом в начале обязательна: без неё переменные не попадут в окно.
Системные настройки и профиль пользователя скрипт не меняет.

На Python 3.9 после установки может понадобиться старая версия ruamel.yaml в
окружении ESP-IDF:

```powershell
& "$env:IDF_TOOLS_PATH\python_env\idf5.4_py3.9_env\Scripts\python.exe" -m pip install "ruamel.yaml==0.17.21" "ruamel.yaml.clib==0.2.8"
```

## Частые ошибки

| Сообщение | Причина | Что сделать |
|---|---|---|
| `This project requires ESP-IDF v5.4.1` | активирована другая версия ESP-IDF | активировать 5.4.1, проверить `idf.py --version` |
| `The radio is built for esp32c6 only` | другой `-DIDF_TARGET` | убрать этот ключ |
| `Invalid STEALTHMESH_PROFILE` | опечатка в профиле | `dev` или `release` |
| `Could not open COM3` | порт занят другим монитором или номер неверный | закрыть другие мониторы, проверить номер порта |
| `Failed to connect to ESP32-C6` | плата не в режиме загрузки или кабель без данных | BOOT + RESET, другой кабель |
| Ошибки ccache или `ruamel.yaml` на Windows | кириллица в профиле или Python 3.9 | [Windows с кириллицей](#windows-с-кириллицей-в-имени-пользователя) |
