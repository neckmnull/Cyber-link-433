# Исходники открытой документации

`python docs/pdf/build.py open_doc docs/Cyber-Link_open.pdf` собирает PDF через Microsoft Edge. Суммы прошивок
берутся из `dist/firmware/MANIFEST.json`, поэтому сначала соберите прошивку. Перед сборкой скрипт печатает,
сколько миллиметров осталось на каждой странице: положительное число значит, что текст не поместился.

Шрифты Unbounded, Golos Text и JetBrains Mono распространяются по лицензии SIL OFL 1.1.
