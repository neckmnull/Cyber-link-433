# Документация Cyber-link 433

Cyber-link 433 — прототип связи между узлами на 433 МГц без сотовой сети и интернета.
Узел состоит из платы Waveshare ESP32-C6-LCD-1.47 (интерфейс и логика) и радиоплаты
EBYTE E22-400MBH-SC (STM32 и LoRa-модуль SX1268). Две рации переписываются со сквозным
шифрованием напрямую или через другие рации ([mesh](MESH_RU.md)), поддерживается и одна [группа до 8 раций](GROUPS_RU.md);
управлять можно ручкой и кнопками, с веб-страницы рации или из приложения на Flutter. Новая прошивка проверена на компьютере и ждёт проверки на платах.

```mermaid
flowchart LR
    subgraph n1["Узел 1"]
        pc1["Компьютер<br/>idf.py monitor"] <-->|USB| c61["ESP32-C6<br/>chat_app"]
        c61 <-->|"UART 115200<br/>GPIO18 / GPIO19"| r1["E22-400MBH-SC<br/>STM32 + SX1268"]
    end
    subgraph n2["Узел 2"]
        r2["E22-400MBH-SC<br/>STM32 + SX1268"] <-->|"UART 115200"| c62["ESP32-C6<br/>chat_app"]
        c62 <-->|USB| pc2["Компьютер<br/>idf.py monitor"]
    end
    r1 <-.->|"LoRa 433 МГц"| r2
```

> [!WARNING]
> Это исследовательский прототип. Независимой проверки шифрования не было;
> не используйте его там, где от связи зависит безопасность.

## С чего начать

| Хочу | Читать |
|---|---|
| **Открыть полную документацию к защите** | [Открытая документация (PDF)](Cyber-Link_open.pdf) |
| Собрать прошивку и прошить плату | [Сборка и прошивка](BUILD_RU.md) |
| **Проверить, что сделано к сдаче** | [Готовность к сдаче](RELEASE_STATUS_RU.md) |
| Узнать, что изменилось и чем это доказано | [Изменения](CHANGES_RU.md) |
| Попробовать рации без железа | [Модель платы](../simulator/README_RU.md) |
| Увидеть найденные ошибки и их тесты | [Реестр ошибок](BUGS_RU.md) |
| Запустить переписку двух раций | [Быстрый старт](C6_CHAT_QUICKSTART_RU.md) |
| Собрать приложение для телефона | [cyber_link_app](../cyber_link_app/README.md) |
| Работать с радиоплатами и стендом | [Стек hardware-инженера](TECH_STACK_HW_RU.md) |
| Понять, как устроен код | [Как устроен код](PROJECT_ANALYSIS_RU.md) |
| Узнать, что реально работает | [Project status](PROJECT_STATUS.md) |
| Разобраться в терминах | [Словарь](GLOSSARY_RU.md) |

## Все документы

**Сборка и запуск**

| Документ | О чём | Язык |
|---|---|:---:|
| [BUILD_RU.md](BUILD_RU.md) | установка ESP-IDF 5.4.1, сборка, прошивка, тесты, CI, частые ошибки | RU |
| [C6_CHAT_QUICKSTART_RU.md](C6_CHAT_QUICKSTART_RU.md) | подключение плат, прошивка, ключи, сопряжение, телефон, замер связи | RU |

**Устройство системы**

| Документ | О чём | Язык |
|---|---|:---:|
| [ESP32_C6_STM32_TRANSPORT.md](ESP32_C6_STM32_TRANSPORT.md) | провод между платами рации, формат кадра | RU |
| [MESH_RU.md](MESH_RU.md) | как сообщения идут через другие рации: правила, формат пакета, проверки, ограничения | RU |
| [NICKS_RU.md](NICKS_RU.md) | ник, поиск рации по номеру, запрос на связь | RU |
| [GROUPS_RU.md](GROUPS_RU.md) | группа до 8 раций: приглашение, смена ключа, подтверждения «2 из 3», ограничения | RU |
| [PROJECT_ANALYSIS_RU.md](PROJECT_ANALYSIS_RU.md) | путь сообщения, за что отвечает каждый файл, где тесты | RU |
| [PROJECT_STATUS.md](PROJECT_STATUS.md) | что реализовано и какие риски безопасности открыты | EN |
| [design/](design/README.md) | предложения по целевой архитектуре, ещё не реализованы | RU, EN |

**Планы**

| Документ | О чём | Язык |
|---|---|:---:|
| [ROADMAP_MINIMAL_RU.md](ROADMAP_MINIMAL_RU.md) | устарел, заменён рабочим планом | RU |
| [DEVELOPMENT_PLAN_RU.md](DEVELOPMENT_PLAN_RU.md) | **рабочий план:** состояние, слабые места Meshtastic и наш ответ, спринты до защиты, фазы после | RU |
| [research/MESHTASTIC_RESEARCH_RU.md](research/MESHTASTIC_RESEARCH_RU.md) | исследование: Meshtastic, MeshCore, Reticulum, правила для 433 МГц, сжатие кириллицы (38 источников) | RU |
| [PLAN_REVIEW_RU.md](PLAN_REVIEW_RU.md) | разбор плана и системы, предложения | RU |
| [ROADMAP.md](ROADMAP.md) | полный инженерный roadmap backend и frontend | RU |
| [P0_EXECUTION_PLAN.md](P0_EXECUTION_PLAN.md) | порядок и критерии задач P0 | RU |
| [frontend_roadmap.md](frontend_roadmap.md) | целевой клиент и Device API | RU |

**Для курса**

| Документ | О чём | Язык |
|---|---|:---:|
| [TECH_STACK_RU.md](TECH_STACK_RU.md) | технический стек со статусами | RU |
| [TECH_STACK_HW_RU.md](TECH_STACK_HW_RU.md) | стек hardware-инженера: платы, интерфейсы, питание, инструменты стенда | RU |
| [GLOSSARY_RU.md](GLOSSARY_RU.md) | словарь проекта | RU |
| [presentation_brief.md](presentation_brief.md) | требования к презентации | RU |

**Правила команды**

| Документ | О чём | Язык |
|---|---|:---:|
| [CONTRIBUTING.md](../CONTRIBUTING.md) | ветки, ревью, обязательные проверки | EN |
| [SECURITY.md](../SECURITY.md) | как сообщать об уязвимостях, работа с секретами | EN |

## Как устроен репозиторий

```text
firmware/src/        прошивка рации
firmware/stm32/      мост UART ↔ LoRa для STM32 на радиоплате E22-400MBH-SC
firmware/config/     вариант сборки и выводы платы
config/              sdkconfig для вариантов dev и release, разметка флеша
tests/               тесты на компьютере; в tests/sim модели чипов, проводов и эфира
tools/               запуск тестов, проверка секретов, прошивка STM32 через ESP32-C6
cyber_link_app/      приложение для телефона (Flutter)
frontend/companion/  веб-страница, которую отдаёт сама рация
hardware/case/       корпус: детали для печати и инструкция по сборке
android/             прежнее приложение на Kotlin, с этой прошивкой не проверялось
docs/                эта документация
```
