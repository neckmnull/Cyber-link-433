# Частые слова 60 языков

`words.txt.xz` собран из списков [FrequencyWords](https://github.com/hermitdave/FrequencyWords)
(`content/2018`, коммит `525f9b56`), автор Hermit Dave, данные OpenSubtitles 2018: до 50 000 слов на язык, самые
частые первыми, без чужих алфавитов. Лицензия списков [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/),
она же действует для `WORDS.DIC`, который из них собирает `python tools/make_word_book.py`.

Чтобы добавить язык, положите `код.txt` со строками «слово число» в папку со всеми списками, допишите код в `ORDER` и
запустите `python tools/make_word_book.py --collect папка`. На обе карты нужен новый файл.

Мало слов в исходных списках: казахский (4 700), армянский (6 900), бретонский, урду.
