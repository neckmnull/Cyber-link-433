# PQC на чипах Espressif ESP32 (цель: ESP32-C6, ESP-IDF 5.4.x): реализации, библиотеки, замеры

Дата сбора: 11.12.2026. Пометки: [C6] = ESP32-C6 RISC-V RV32IMAC 160 МГц; [C5] = ESP32-C5 RISC-V; [ESP32] = оригинальный ESP32 Xtensa LX6 (240 МГц, двухъядерный). Xtensa-числа напрямую на C6 переносить нельзя (другая ISA, другие оптимизации в библиотеках).

## 1. Замеры ML-KEM / ML-DSA / SLH-DSA / Falcon на ESP32-семействе

### Takeaway
Есть одна прямая рецензируемая работа на ESP32-C6 (PLOS ONE, авг. 2026, liboqs 0.14.0, ESP-IDF 5.5.1, -Og): все наборы ML-KEM/ML-DSA работают без PSRAM, ML-KEM-512+ML-DSA-44 вместе ~2,0 с, ML-KEM-768+ML-DSA-65 ~3,2 с, ограничивает память, а не время. Espressif сама публикует ML-DSA-65 verify ~44 мс на ESP32-C5 при 80 МГц (≈3,53 млн тактов) и ~22 мс в другом примере. Пооперационные таблицы для C6 в PLOS опубликованы только картинками; точные мс по операциям я не извлёк.

### Cited Findings
**ESP32-C6 (RISC-V, 160 МГц), Karcz, Niemiec, Kourtis, Köppl, PLOS ONE 21(8): e0355179, опубл. 18.08.2026**: [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- Библиотека: liboqs 0.14.0 (урезанная embedded-сборка, форк github.com/dk379x/liboqs); ESP-IDF 5.5.1 + FreeRTOS; GCC 14.2.0 riscv32-esp-elf; **оптимизация по умолчанию Debug (-Og)**, так что числа пессимистичны; RNG = `esp_random()` напрямую, без DRBG; PSRAM нет. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- Комбинация ML-KEM + ML-DSA (Table 8): ~2,0 с (512/44), ~3,15 с (768/65), ~5,1 с (1024/87) на базовой нагрузке. Нагрузка с BLE/Wi-Fi добавляет +4,6% (512/44), +11,0% (768/65), +7,4% (1024/87). [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179); в поисковом сниппете для 512/44 указано 1 986 мс и ~325 KB памяти; для 768/65 3 153 мс. [PLOS PDF](https://journals.plos.org/plosone/article/file?type=printable&id=10.1371%2Fjournal.pone.0355179)
- ML-KEM-1024 ≈ 2,5× времени ML-KEM-512; у ML-DSA подпись самая дорогая операция, проверка дешевле. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- Минимум свободной кучи (ML-KEM): >328 kB базово; 248–251 kB с BLE; 122–125 kB с Wi-Fi. Наибольший свободный блок: 303 104 B, 229 376 B (BLE), 104 448 B (Wi-Fi). Для ML-DSA: 322–328 / 242–248 / 116–122 kB. Комбинация KEM+DSA при полной нагрузке: 110–118 kB свободной кучи, наибольший блок 90–102 kB. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- Flash: ML-KEM добавляет ~91,8 kB (+58,8%, образ ~248 kB); ML-DSA или SLH-DSA по отдельности ~+253 kB (образ >409 kB). [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- SLH-DSA на C6: варианты SHA2 занимают от долей секунды до десятков минут; SHAKE-варианты на 1–2 порядка медленнее SHA2; худший случай SLH-DSA-SHAKE-192s sign >15 500 с. Аппаратный SHA даёт 1,2–1,3× на 128-битных наборах SHA2, >5× на 192/256, 10,1× на SLH-DSA-SHA2-256s sign. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- Код бенчмарка: MIT, github.com/dk379x/pqc-embedded-evaluation (ESP-IDF 5.5.1, target esp32c6). [GitHub](https://github.com/dk379x/pqc-embedded-evaluation)

**ESP32-C5 (RISC-V, 80 МГц), блог Espressif, 14.10.2026, компонент esp-pqc**: [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/)
- Гибридная проверка при загрузке: SHA-256 (аппаратный) ~30 мс / 2 465 694 такта; **ML-DSA-65 verify (программно) ~44 мс / 3 533 980 тактов**; RSA-PSS-3072 verify (аппаратный) ~13 мс / 1 095 604 такта; итого ~91 мс / 7,33 млн тактов.
- ML-DSA-65 verify ~22 мс в примере `signature_basic` (чип и частота не указаны).
- Гибридный TLS 1.3 X25519MLKEM768 + сертификаты ML-DSA-65: ~300 мс handshake на ESP32-C5 в локальной сети.
- Размеры: key share X25519MLKEM768 1 216 B; pk ML-DSA-65 1 952 B; подпись 3 309 B; тестовый CA-сертификат 7 571 B; нужно увеличивать I/O-буферы mbedTLS.

**ESP32 (Xtensa LX6, 240 МГц), wolfSSL, TLS 1.3, Gillot/Buchanan/Turino, arXiv 2610.27766 (окт. 2026)**: [arXiv](https://arxiv.org/html/2610.27766)
- Медиана полного handshake: ML-KEM-512+ML-DSA-44 115,2 мс; ML-KEM-768+ML-DSA-44 121,2 мс; ML-KEM-768+ML-DSA-65 146,6 мс; ML-KEM-768+ML-DSA-87 175,8 мс; X25519+ECDSA P-256 999,4 мс; ECDHE P-256+ECDSA 126,3 мс.
- X25519 на Xtensa очень медленный (keygen 379,65 мс), потому что у wolfSSL нет Xtensa-ассемблера для Curve25519. Для ESP32-C6 цитируется Pajkos et al. (2025): X25519 keygen 14,33 мс (первоисточник я не нашёл, **не проверено**).
- Falcon в wolfSSL не реализован (по утверждению статьи). Пооперационные числа, RAM и версии wolfSSL/ESP-IDF не приведены.

**ESP32 (Xtensa), wolfSSL 5.8.2 под Zephyr, arXiv 2603.10274** (только сниппет поиска, сам текст не читал): ML-KEM-512 + ML-DSA-44 = ~888 kB flash, пик кучи ~97 kB при лимите ~105 kB. [arXiv](https://arxiv.org/pdf/2603.10274)

**ESP32 (Xtensa, двухъядерный), Kyber-512, Segatz & Al Hafiz, arXiv 2503.10207 (март 2025)**: разбиение по двум ядрам даёт 1,21×/1,22×/1,20× (keygen/encaps/decaps); вместе с SHA/AES-сопроцессорами 1,72×/1,84×/1,69×. Абсолютных мс в аннотации нет. [arXiv](https://arxiv.org/abs/2503.10207). На одноядерном C6 часть с двумя ядрами неприменима.

**ESP32-WROOM-32 (Xtensa), Lucaciu & Popescu, MDPI Applied Sciences 16(12):5781, 08.06.2026**: [MDPI](https://www.mdpi.com/2076-3417/16/12/5781)
- ML-DSA-65 и ML-DSA-87 **не запустились**: «Stack consumption exceeded 64 KB», сбросы WDT и stack panic.
- Остальные числа подозрительны (Kyber encaps/decaps 0,018–0,022 мс, Falcon verify 0,001 мс, Falcon-1024 keygen 69 480 мс). Для ESP32 на 240 МГц это физически неправдоподобно; внутри статьи RAM-цифры противоречат друг другу. **Как количественный источник не использовать.**

**ESP32 LoRa, SciTePress SECRYPT 2025, подписи**: по аннотации эталонная реализация Dilithium не исполнилась на MCU из-за RAM и таймингов; Dilithium обогнал Falcon. [SciTePress](https://www.scitepress.org/Papers/2025/135084/135084.pdf)

**ESP32 DevKit, Do & Dinh, ETASR (апр. 2026)**: Kyber + Dilithium одновременно на одном MCU, реальные замеры; конкретные числа не извлечены. [ETASR](https://etasr.com/index.php/ETASR/article/view/17148)

**Классика на ESP32-C6, 160 МГц, CycloneCRYPTO 2.5.0, GCC -O3 (Oryx Embedded)**: [Oryx](https://www.oryx-embedded.com/benchmark/espressif/crypto-esp32-c6.html)
- X25519: keygen 17 мс, shared secret 16 мс (программно). Ed25519: генерация 30 мс, проверка 28 мс.
- ECDSA P-256: программно 80/73 мс, аппаратно 84/77 мс (gen/verify). ECDH P-256: программно 70/70 мс, аппаратно 80/80 мс. Аппаратный ECC-путь в этой библиотеке не быстрее программного.

### Inferences
- Пооперационно на C6 (из 2,0 с на пару ML-KEM-512+ML-DSA-44 при -Og, где большую часть занимает подпись ML-DSA): ML-KEM-768 encaps/decaps должен укладываться в десятки мс. Сборка с -O2 и mlkem-native/mldsa-native (RV32IM-бэкенд) должна дать заметно меньше. Это оценка, а не замер.
- ML-DSA-65 verify ~44 мс на C5 при 80 МГц ⇒ на C6 при 160 МГц порядок ~20–25 мс (совпадает с 22 мс `signature_basic`). Это экстраполяция по такту, не замер на C6.
- Handshake-время сессии на C6 будет определяться не криптографией (≤ сотен мс), а эфиром (LoRa/BLE) и размерами ключей и подписей.
- SLH-DSA (особенно SHAKE) на C6 непрактичен для интерактивной подписи; допустим разве что для редкой проверки (verify дешевле), например подписи прошивки.

### Gaps
- Пооперационные таблицы PLOS (Tables 4–11, в т.ч. **стек**) доступны только картинками; PMC закрыт CAPTCHA. Точных мс по keygen/encaps/decaps/sign/verify для C6 у меня нет; их можно взять из S1 Table статьи или прогнать код dk379x.
- Falcon/FN-DSA, LMS/XMSS, HQC: замеров именно на ESP32-C6/C3 не нашёл. Falcon-512 verify на RV32 без FPU: verify целочисленный и должен быть быстрым, но **не проверено**; Falcon sign без FPU требует эмуляции плавающей точки и медленный (общеизвестно, ESP32-специфичных чисел не нашёл).
- Pajkos et al. 2025 (X25519 на C6 14,33 мс) не найден как первоисточник.
- ESP32-S3/P4 PQC-замеров с цифрами не нашёл.

## 2. Библиотеки и статус интеграции в ESP-IDF (декабрь 2026), лицензии

### Takeaway
В штатном ESP-IDF/mbedTLS ML-KEM и ML-DSA на уровне публичного API **нет**. Есть: (а) esp-pqc от Espressif (Apache-2.0, liboqs-форк, экспериментальный, **только ESP-IDF ≥ 6.0**); (б) wolfSSL (ML-KEM/ML-DSA/LMS/XMSS, но GPLv3 или платная коммерческая лицензия); (в) mlkem-native / mldsa-native (Apache-2.0/ISC/MIT, формально верифицированные; у mldsa-native есть RV32IM-бэкенд). Для проприетарного проекта на ESP-IDF 5.4.x самый чистый путь: портативный C из mlkem-native + mldsa-native как обычный компонент ESP-IDF, для X25519 использовать mbedTLS из IDF или Monocypher.

### Cited Findings
- **Mbed TLS / TF-PSA-Crypto**: TF-PSA-Crypto 1.2.0 содержит pure ML-DSA-87 только на уровне driver dispatch (`psa_driver_wrapper_*`), флаги `TF_PSA_CRYPTO_PQCP_MLDSA_ENABLED`, `TF_PSA_CRYPTO_PQCP_MLDSA_87_ENABLED`; «not yet for general use»; идёт интеграция mldsa-native, mlkem-native «тоже будет», сроков нет (комментарий мейнтейнера 20.07.2026; issue закрыт как not planned). [GitHub issue #10834](https://github.com/Mbed-TLS/mbedtls/issues/10834)
- В официальном roadmap Mbed TLS ML-DSA (начальная поддержка) и ML-KEM стоят на 2026 CQ2; судя по комментариям выше, срок сдвинулся. [Roadmap](https://mbed-tls.readthedocs.io/en/latest/project/roadmap/)
- PR по ML-DSA-87 public key в TF-PSA-Crypto ещё открыт; в нём сказано, что поддержка ML-DSA неполная. [PR #912](https://github.com/Mbed-TLS/TF-PSA-Crypto/pull/912)
- LMS в Mbed TLS: legacy API `mbedtls_lms_*` (только LMS_SHA256_M32_H10 + LMOTS_SHA256_N32_W8, 1024 подписи на ключ); источник **вторичный** (сводка поиска по GitHub-заметке, не проверено по changelog). [поисковая сводка / Mbed TLS roadmap](https://mbed-tls.readthedocs.io/en/latest/project/roadmap/)
- **esp-pqc (Espressif)**: Apache-2.0 (у вложенных liboqs/mbedTLS свои лицензии); liboqs + override mbedTLS с гибридным TLS 1.3 (X25519MLKEM768, ML-DSA-65-сертификаты); **требует ESP-IDF v6.0+**; цели: ESP32, C2, C3, C5, C6, C61, H2, P4, S2, S3; статус «for experimentation and evaluation only… not a production solution»; релизов нет; Kconfig `CONFIG_LIBOQS_*`, `CONFIG_MBEDTLS_USE_BUNDLED_PQC`. [GitHub esp-pqc](https://github.com/espressif/esp-pqc); [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/)
- **mldsa-native (pq-code-package)**: Apache-2.0 / ISC / MIT; C90; CBMC доказывает отсутствие UB в C-коде; HOL-Light/s2n-bignum доказывают корректность и постоянное время для AArch64/x86_64 **и RV32IM-арифметического бэкенда**; есть `MLD_CONFIG_REDUCE_RAM` и restartable-подпись для ограничения времени; пользователи: AWS-LC, liboqs, TF-PSA-Crypto, CHERIoT-PQC. [GitHub mldsa-native](https://github.com/pq-code-package/mldsa-native)
- **mlkem-native**: Apache-2.0 / ISC / MIT; бэкенды: портативный C, AArch64, x86_64, RV64 RVV, ppc64le, экспериментальный Armv8.1-M; **RV32-бэкенда нет** (на C6 будет портативный C); C-код защищён от KyberSlash/clangover; используется liboqs ≥ 0.13.0 по умолчанию, AWS-LC ≥ 1.50.0. [GitHub mlkem-native](https://github.com/pq-code-package/mlkem-native)
- **wolfSSL**: компонент в Espressif Component Registry; лицензия GPLv3-or-later или коммерческая. [Registry readme](https://components.espressif.com/components/wolfssl/wolfssl/versions/5.8.2~1/readme); [wolfSSL Espressif](https://www.wolfssl.com/Espressif/). ML-KEM/ML-DSA в wolfSSL имеют CAVP #5041; модуль wolfCrypt FIPS 140-3 включает ML-KEM, ML-DSA, SLH-DSA. [wolfSSL blog](https://www.wolfssl.com/?p=48288)
- **liboqs_mlkem** (компонент david-cermak в реестре): MIT, но в readme сказано, что внутри код из нескольких источников с разными лицензиями. [Registry](https://components.espressif.com/components/david-cermak/liboqs_mlkem/versions/0.1.0/readme)
- liboqs использует mlkem-native как реализацию ML-KEM по умолчанию с 0.13.0. [mlkem-native](https://github.com/pq-code-package/mlkem-native)

### Inferences
- Для ESP-IDF 5.4.x готового «официального» PQC нет: esp-pqc требует 6.0+, а штатный mbedTLS 3.6 из IDF ML-KEM/ML-DSA не содержит. Варианты: обновиться на IDF 6.x и взять esp-pqc (оценочный, не production), или вендорить mlkem-native + mldsa-native как компонент (permissive-лицензии, совместимо с проприетарным кодом, лучшие гарантии constant-time).
- wolfSSL технически самый полный (в т.ч. LMS/XMSS, TLS 1.3 PQC), но для закрытого проекта нужна покупка коммерческой лицензии.
- liboqs (MIT, с компонентами под разными лицензиями) тяжёлый по flash (+92 kB для ML-KEM, +253 kB для ML-DSA в замере PLOS); для MCU разумнее брать отдельные pq-code-package-библиотеки.
- Классическая половина гибрида: X25519/Ed25519 есть в mbedTLS из IDF (X25519 есть в mbedTLS; Ed25519 в mbedTLS 3.6 нет, это общеизвестно, но **не проверено здесь**). Monocypher (CC0/BSD-2) или TweetNaCl-подобные варианты дают X25519+EdDSA компактно; на C6 X25519 ≈ 16–17 мс (Oryx). Отдельных C6-замеров Monocypher/libsodium не нашёл.

### Gaps
- Не нашёл официальных changelog mbedTLS 4.x / TF-PSA-Crypto 1.3 с подтверждением ML-KEM; сообщения о «TF-PSA-Crypto 1.3.0 experimental ML-DSA» исходят из автогенерированного репозитория и **не проверены**.
- Не проверял, что именно содержит ESP-IDF 6.x штатно (версия mbedTLS 4.x / TF-PSA-Crypto в IDF 6.0) по release notes.
- Лицензию Monocypher/libsodium и их ESP-IDF-компоненты отдельно не проверял (по памяти Monocypher CC0/BSD-2, libsodium ISC; **не проверено**).

## 3. Аппаратные ускорители ESP32-C6 для PQC, стоимость Keccak, TRNG

### Takeaway
SHA-3/SHAKE (Keccak) на ESP32-C6 аппаратно не ускоряется; программный SHA3-256 ≈ 0,72 MB/s против аппаратного SHA-256 ≈ 12,2 MB/s (≈17×). Поскольку ML-KEM и ML-DSA тратят значительную долю времени в SHAKE, аппаратный SHA-256 им не помогает (помогает только SLH-DSA-SHA2). `esp_random()` даёт истинно случайные числа только при включённом RF или после `bootloader_random_enable()`; для генерации ключей нужно засеять DRBG при активном источнике энтропии.

### Cited Findings
- ESP32-C6 @160 МГц, CycloneCRYPTO 2.5.0, -O3: SHA-256 программно 1,669 MB/s, аппаратно 12,195 MB/s; SHA3-256 (программно) 0,722 MB/s, SHA3-512 0,386 MB/s; AES-128-CTR (аппаратно) ~4,2 MB/s, AES-GCM ~0,9 MB/s. [Oryx](https://www.oryx-embedded.com/benchmark/espressif/crypto-esp32-c6.html)
- В esp-pqc аппаратно ускоряются только SHA-256 и RSA/ECDSA; ML-DSA verify идёт целиком в ПО; Keccak-ускорение не упоминается. Espressif заявляет, что будущие SoC получат отдельный PQC-ускоритель и встроенный PQC Secure Boot (план, не факт). [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/)
- PLOS: ускорители C6 перечислены как AES, SHA (статья называет SHA-256 и SHA-512), TRNG; для PQC ускорения нет; аппаратный SHA ускоряет только SLH-DSA-SHA2 (до 10,1×). [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179). **Противоречие, не проверено**: по моим сведениям SHA-ускоритель ESP32-C6 по TRM поддерживает SHA-1/SHA-224/SHA-256 без SHA-512; нужно сверить с ESP32-C6 TRM, глава SHA Accelerator.
- На ESP32 (Xtensa) Kyber-512 с SHA/AES-сопроцессорами ускоряется в 1,69–1,84× (вместе с двумя ядрами); вероятно, за счёт замены симметричных примитивов. Деталей (90s-вариант?) не видел. [arXiv 2503.10207](https://arxiv.org/abs/2503.10207)
- **TRNG / esp_random (ESP-IDF v6.1.1, ESP32-C6)**: истинная случайность гарантирована, если включён RF (Wi-Fi/BT/802.15.4), или вызван `bootloader_random_enable()` (SAR ADC), или работает загрузчик второй стадии; иначе вывод «should be considered as pseudo-random only». `bootloader_random_disable()` нужно вызвать до использования ADC/RF; enable/disable небезопасны, если RF/ADC используется другим кодом. Рекомендация: засеять программный DRBG (CTR-DRBG/HMAC-DRBG) истинными числами. `esp_random()` ограничен ~15–75 кГц. [ESP-IDF docs](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/system/random.html)
- PLOS-бенчмарк использовал `esp_random()` напрямую без DRBG. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)

### Inferences
- Если в проекте RF ESP32-C6 (Wi-Fi/BLE) выключен, а радио внешнее (LoRa-модули по UART), то при генерации ключей нужно явно вызывать `bootloader_random_enable()`, набрать энтропию в HMAC-/CTR-DRBG (или SHAKE-based DRBG) и затем `bootloader_random_disable()`, не пересекаясь с использованием ADC.
- Keccak-доля: ML-KEM-768 encaps на портативном C у ARM-MCU обычно тратит ~50–70% времени в Keccak (общее наблюдение из pqm4, **не проверено для RV32**); на C6 оптимизация Keccak-f[1600] под RV32 даёт наибольший выигрыш.
- AES/SHA-256-ускорители полезны для симметричной части протокола (AEAD, HKDF/HMAC), а не для самих ML-KEM/ML-DSA.

### Gaps
- Точный перечень SHA-режимов ускорителя C6 (SHA-512 есть или нет) не сверен с TRM.
- Замеров Keccak-f[1600] в тактах на RV32IMAC (C3/C6) не нашёл.
- Полезность ECC-ускорителя C6 для X25519 не подтверждена: он для Weierstrass P-192/P-256; по замеру Oryx аппаратный P-256 даже медленнее программного.

## 4. Side-channel, хранение ключей, Secure Boot с PQ-подписью

### Takeaway
ESP32-C6 ROM Secure Boot V2 поддерживает только классические схемы (RSA-3072 / ECDSA). PQ-проверка возможна только программно во втором загрузчике: так делает экспериментальный `pqc_boot_verify` от Espressif (ML-DSA-65, C3/C5/C6, IDF ≥ 6.0). Для constant-time на RV32 предпочтительны mlkem-native/mldsa-native (защита от KyberSlash, формальные доказательства constant-time для RV32IM-бэкенда ML-DSA). DS-периферия C6 умеет только RSA; PQ-ключи придётся хранить в зашифрованной NVS/flash.

### Cited Findings
- `pqc_boot_verify`: ROM проверяет второй загрузчик классически; второй загрузчик проверяет ML-DSA-65 по SHA-256 образа + классическому сектору подписи, затем классическую подпись; поддержка ESP32-C3, C5, C6; блок PQC-подписи 8 KB плюс классический сектор 4 KB; «экспериментально». [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/); [esp-pqc](https://github.com/espressif/esp-pqc)
- В ESP-IDF ECDSA Secure Boot V2 отключён для ESP32-H2, C5, P4 (и preview H4) из-за уязвимости в ECDSA-потоке; для P4 рекомендован RSA-вариант. [ESP-IDF releases](https://github.com/espressif/esp-idf/releases); [Secure Boot v2 P4 docs](https://docs.espressif.com/projects/esp-idf/en/stable/esp32p4/security/secure-boot-v2.html)
- LMS/XMSS в Secure Boot ESP-IDF не найдены ни для одного чипа. [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/)
- mlkem-native: C-код защищён от KyberSlash (секретозависимое деление) и clangover; предполагается постоянное время 32×32-умножения; power/EM-атаки и fault injection вне модели. [mlkem-native](https://github.com/pq-code-package/mlkem-native)
- mldsa-native: secret-independent timing доказан в HOL-Light для RV32IM-бэкенда; `rej_uniform` намеренно переменного времени (работает с публичными данными). [mldsa-native](https://github.com/pq-code-package/mldsa-native)
- wolfSSL Ed25519 на ESP32 имеет известную DPA-слабость (по утверждению статьи). [arXiv 2610.27766](https://arxiv.org/html/2610.27766)

### Inferences
- RV32IMAC ESP32-C6 имеет аппаратное деление (`div`/`rem`). Его латентность на этом ядре, скорее всего, зависит от данных (типично для небольших RISC-V ядер, **не проверено** для C6). Поэтому KyberSlash-уязвимые реализации (старые PQClean/reference Kyber до начала 2024) применять нельзя; mlkem-native и современный liboqs (≥ 0.13, на mlkem-native) от этого защищены.
- Код из flash через кэш: тайминги промахов кэша могут зависеть от адресов, но PQC-реализации без секретозависимых обращений к таблицам (mlkem/mldsa-native) этому не подвержены. Для горячих функций можно `IRAM_ATTR`.
- Хранение ключей: долговременный ML-DSA/ML-KEM-секрет (или 32-байтовое seed, из которого он детерминированно выводится) хранить в NVS с NVS-encryption + flash encryption. Ключ NVS-шифрования на C6 можно выводить через HMAC-периферию из eFuse-ключа (схема ESP-IDF «HMAC-based NVS encryption»; по памяти, **не проверено** в этой сессии). Хранить только seed (32 B для ML-KEM d‖z = 64 B, для ML-DSA ξ = 32 B) экономит место и упрощает защиту.
- DS-периферия (только RSA) для PQ-ключей бесполезна.

### Gaps
- Нет измерений латентности `div` на ядре ESP32-C6 и анализа side-channel PQC на C6.
- HMAC-based NVS encryption для C6 и детали eFuse-блоков в этой сессии не перепроверял по документации.
- Планы Espressif насчёт PQC в ROM Secure Boot для C5/P4/H4 сформулированы только как «future SoCs»; конкретных чипов не названо.

## 5. Бюджет памяти: ML-KEM-768 + ML-DSA-44/Falcon-512 verify + X25519 + FreeRTOS-приложение в ~512 KB SRAM

### Takeaway
По замеру на C6 (liboqs, без PSRAM) комбинация ML-KEM + ML-DSA оставляет >300 kB свободной кучи без радио; даже с Wi-Fi остаётся ~110–118 kB при наибольшем блоке 90–102 kB. Значит, ML-KEM-768 + ML-DSA-44 + X25519 + дисплейный буфер + два UART-драйвера в ~512 KB SRAM C6 помещаются, особенно если Wi-Fi/BLE не используются. Основной риск: **стек задачи**. ML-DSA в эталонной реализации требует десятки KB стека (на ESP32 ML-DSA-65/87 упали при >64 KB). Нужны отдельная крипто-задача с большим стеком или reduced-RAM-сборка mldsa-native.

### Cited Findings
- C6, liboqs: минимум свободной кучи при KEM+DSA 316–325 kB без нагрузки, 110–118 kB при полной нагрузке (BLE+Wi-Fi); наибольший блок 294 912–303 104 B / 90 112–102 400 B. [PLOS](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0355179)
- ESP32 (Xtensa): ML-DSA-65/87 «Stack consumption exceeded 64 KB» → WDT/stack panic (библиотека не указана, вероятно эталонная). [MDPI](https://www.mdpi.com/2076-3417/16/12/5781)
- wolfSSL 5.8.2 на ESP32/Zephyr: пик кучи ~97 kB для TLS 1.3 с ML-KEM-512 + ML-DSA-44; flash ~888 kB (только сниппет). [arXiv 2603.10274](https://arxiv.org/pdf/2603.10274)
- mldsa-native: `MLD_CONFIG_REDUCE_RAM` уменьшает RAM ценой скорости; константы `MLD_TOTAL_ALLOC_*` в `mldsa_native.h` дают потребление памяти по набору и операции; `./scripts/tests stack` измеряет стек. [mldsa-native](https://github.com/pq-code-package/mldsa-native)
- esp-pqc: для PQC-TLS нужно увеличивать I/O-буферы mbedTLS; пример `kem_basic` печатает heap/stack в рантайме. [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/); [esp-pqc](https://github.com/espressif/esp-pqc)
- Размеры объектов (FIPS 203/204, из блога Espressif для 65/768): ML-DSA-65 pk 1 952 B, подпись 3 309 B; гибридный key share X25519MLKEM768 1 216 B. [Espressif blog](https://developer.espressif.com/blog/2026/10/esp32-post-quantum-cryptography/)

### Inferences
- Грубый бюджет на C6 без Wi-Fi/BLE: ESP-IDF + FreeRTOS + 2 UART-драйвера (буферы по несколько KB) + дисплейный буфер (например 128×64 монохром = 1 KB; 240×240 RGB565 полный кадр = 115 KB, частичный буфер LVGL ~10–20 KB) + крипто-задача со стеком ~32–64 KB (под эталонный ML-DSA) или ~12–20 KB (под reduced-RAM / stack-optimised реализации, **оценка, не замер**) + ключи и шифротексты (ML-KEM-768 sk 2 400 B, pk 1 184 B, ct 1 088 B; ML-DSA-44 pk 1 312 B, sig 2 420 B, sk 2 560 B, это стандартные размеры FIPS 203/204). Итог явно < 300 kB, запас большой.
- Практично держать ровно одну крипто-задачу (KEM/DSA выполняются последовательно), чтобы не дублировать большие стеки. Стеки остальных задач (UART RX, UI, радио-протокол) стандартные 3–8 KB. Можно временно выделять рабочие буферы ML-DSA из кучи, а не на стеке.
- Flash 4 MB: liboqs-сборка ML-KEM+ML-DSA ~+350 kB (PLOS); с mlkem-native/mldsa-native ожидаемо меньше (**оценка**). При OTA с двумя слотами по ~1,5 MB это помещается.
- Falcon-512 verify как альтернатива ML-DSA-44: меньше подпись (~666 B vs 2 420 B), что важно для узкой радиолинии; но подходящей permissive-библиотеки с замерами на C6 я не нашёл, и FN-DSA (FIPS 206) по состоянию на этот сбор в источниках не фигурирует как финальный.

### Gaps
- Нет прямого замера стека ML-KEM-768 / ML-DSA-44 на C6 (таблица стека PLOS только картинкой). Нет C6-цифр для mlkem-native/mldsa-native; их надо измерить самим (`./scripts/tests stack` на хосте + `uxTaskGetStackHighWaterMark` на устройстве).
- Нет данных о совместной работе с конкретным дисплейным драйвером; бюджет выше дан как оценка.
- Статус FIPS 206 (FN-DSA) в декабре 2026 не проверял (вне моей зоны).
