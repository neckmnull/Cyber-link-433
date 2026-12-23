// Steps of the show. Each one sets every condition it needs; `leave` puts back what it has broken.
const calm = async (b, place, metres, height = 1.5, pods = 0) => {
  if (b.state.radios.some(r => r.limit !== 10)) await b.act("0 hops 10");
  if (b.state.stations.length !== pods || b.state.stations.some(s => !s[0])) await b.act("0 stations 0"), await b.act("0 stations " + pods);
  for (const line of [`0 place ${place}`, `0 height ${height}`, "0 noise 0", "0 loss 0", `0 distance ${metres}`]) await b.act(line);
  for (const n of [1, 2]) for (const line of ["celsius 25", "battery 3.95"]) await b.act(`${n} ${line}`);
};
const sent = (b, text) => b.act("1 console " + text);
const verdict = s => /Доставлено|Не доставлено/.exec(s.radios[0].lines[2])?.[0];
const talk = async (b, text, seconds = 40) => {
  await b.act("1 wake"); // the screen goes dark after a minute
  await sent(b, text);
  await b.wait(500);
  await b.until(s => verdict(s), seconds);
  return verdict(b.state) === "Доставлено";
};
// Both radios move to SF9 by agreement, so they have to hear each other first.
const speed = async (b, far) => {
  const sf = far ? 9 : 7;
  if (b.state.radios.every(r => r.sf === sf)) return;
  await b.act("0 stations 0");
  await b.act("0 distance 300");
  for (let k = 0; k < 4 && !b.state.radios.every(r => r.sf === sf); k++) {
    await b.act("1 console /range " + (far ? "far" : "near"));
    await b.act("0 speed 15");
    await b.until(s => s.radios.every(r => r.sf === sf), 4);
  }
  await b.act("0 speed 1");
};

const pods = n => n + (n % 10 === 1 && n !== 11 ? " плату" : n % 10 > 1 && n % 10 < 5 && (n < 10 || n > 20) ? " платы" : " плат");

export const story = [
  {
    title: "Обмен ключами",
    about: "две рации сверяют шесть цифр",
    text: "Рации обмениваются открытыми ключами X25519 по 433 МГц. На обоих экранах появятся одинаковые шесть цифр.",
    async play(b) {
      b.look("place");
      await calm(b, 1, 800);
      await b.linked(false);
      await b.act("0 exchange");
      await b.wait(500);
      if (await b.until(s => s.radios.every(r => r.sas), 30)) b.say(`На обеих рациях код ${b.state.radios[0].sas}. Если бы кто-то встал между ними, цифры бы не совпали.`);
      await b.until(s => !s.pairing, 40);
      await speed(b, false);
      await b.act("0 distance 800");
      b.say("Ключи согласованы, канал зашифрован. Каждая волна на сцене соответствует настоящему пакету прошивки.");
    }
  },
  {
    title: "Сообщение дошло",
    about: "красная волна туда, светлая обратно",
    text: "Первая рация шифрует текст новым ключом и передаёт его чирпами LoRa. «Доставлено» появится только после ответа второй рации.",
    async play(b) {
      b.look("place");
      await b.linked();
      await speed(b, false);
      await calm(b, 1, 800);
      const done = await talk(b, "Вышли к реке, ждите у моста");
      const p = b.state.air.findLast(x => x[3] === 0xe1);
      b.say(done ? `Доставлено. Сообщение заняло в эфире ${p[4]} байт, вторая рация услышала его на уровне ${b.whole(p[5])} дБм.` : "Подтверждение не пришло, поэтому рация честно пишет «Не доставлено».");
    }
  },
  {
    title: "Лес гасит сигнал",
    about: "сообщение не доходит, рация это знает",
    text: "Между рациями лес и больше предела дальности по расчёту. Волны гаснут, не дойдя до второй рации.",
    async play(b) {
      b.look("place");
      await b.linked();
      await speed(b, false);
      await calm(b, 2, 2000);
      await b.act("0 speed 3");
      const done = await talk(b, "Есть кто на связи?", 60);
      await b.act("0 speed 1");
      const heard = b.state.radios[1].rows.at(-1)?.includes("Есть кто на связи?");
      b.say(done ? "На этот раз прошло: за пределом дальности связь становится случайной." : heard ? "Текст дошёл, но ответы потерялись. Без ответа рация не утверждает, что сообщение принято, и пишет «Нет ответа»." : "Приёмник не разобрал ни одной попытки: чирпы тонут в шуме. На экране «Нет ответа», ложного подтверждения нет.");
    }
  },
  {
    title: "Плата посередине помогает",
    about: "тот же лес, сообщение идёт через неё",
    text: "Между рациями встала плата EBYTE, у неё есть только питание. Ключей она не знает и пересылает зашифрованный пакет.",
    async play(b) {
      b.look("place");
      await b.linked();
      await speed(b, false);
      await calm(b, 2, 2000, 1.5, 1);
      await b.wait(1500);
      const done = await talk(b, "Слышите нас через лес?", 40) || await talk(b, "Повторяю: слышите нас?", 40);
      const hops = b.state.radios[0].notes.at(-1)?.[6];
      b.say(done ? hops ? `Доставлено через ${pods(hops)}. Соседи отвечают друг другу «получил», а «Доставлено» появляется только после зашифрованного подтверждения второй рации.` : "На этот раз отражения помогли, и рации услышали друг друга напрямую." : "Лес гасит сигнал и на половине пути. Рация это видит и не пишет «Доставлено».");
    }
  },
  {
    title: "Цепочка из десяти плат",
    about: "дорогу рации находят сами",
    text: "По пути может быть до 10 раций, в настройках до 15. Первое сообщение ищет дорогу, следующие идут по ней от соседа к соседу.",
    async play(b) {
      b.look("place");
      await b.linked();
      await speed(b, false);
      await calm(b, 1, 22000, 1.5, 10);
      await b.act("0 speed 3");
      for (let k = 1; k < 4 && !await talk(b, "Проверка цепочки " + k, 60); k++);
      await b.act("0 speed 1");
      const done = await talk(b, "Все на месте, выходим", 60), hops = b.state.radios[0].notes.at(-1)?.[6];
      b.say(done ? `Доставлено через ${pods(hops)}. Луч показывает настоящий путь пакета. Расстояния взяты из модели МСЭ, в поле их не измеряли.` : "Цепочка длинная, и одного потерянного пакета хватает. Рация ищет дорогу заново, повторите шаг.");
    }
  },
  {
    title: "Дальний режим SF9",
    about: "обе рации переходят по договорённости",
    text: "Рации договариваются по защищённому каналу и вместе переходят на SF9. Передача медленнее, зато приёмник разбирает сигнал на 5 дБ слабее.",
    async play(b) {
      b.look("place");
      await b.linked();
      await calm(b, 1, 300);
      await speed(b, true);
      await b.act("0 distance 3550"); // behind the limit of SF7, 5 dB inside the limit of SF9
      const done = await talk(b, "Дальний режим, как слышно?", 30) || await talk(b, "Повторяю, как слышно?", 30);
      b.say(`${done ? "Доставлено" : "На этот раз не дошло"}. Здесь SF7 уже за своим расчётным пределом, а SF9 ещё принимает. Километры взяты из модели МСЭ, в поле их не измеряли.`);
    },
    leave: b => speed(b, false)
  },
  {
    title: "Поднять рации",
    about: "высота важнее мощности",
    text: "Та же мощность, то же поле, но рации подняты на мачты высотой 10 метров. Земля меньше гасит сигнал, и предел связи уходит дальше.",
    async play(b) {
      b.look("place");
      await b.linked();
      await calm(b, 1, 6000, 1.5);
      await b.wait(1800);
      await b.act("0 height 10");
      const done = await talk(b, "Подняли рации на мачты");
      b.say(done ? "С земли на шести километрах связи по расчёту нет, с высоты 10 метров она есть с запасом." : "Не дошло с первого раза, попробуйте ещё.");
    },
    leave: b => b.act("0 height 1.5")
  },
  {
    title: "Рядом говорит тише",
    about: "мощность по расстоянию",
    text: "С каждым «получил» сосед сообщает, насколько хорошо он слышал. Если запас большой, рация убавляет мощность.",
    async play(b) {
      b.look("place");
      await b.linked();
      await speed(b, false);
      const power = () => b.state.air.findLast(x => x[1] === 1 && x[3] === 0xe1)?.[11], watt = dbm => b.comma(10 ** (dbm / 10), 0);
      await calm(b, 1, 3000);
      await talk(b, "Идём к вам");
      const far = power();
      await calm(b, 1, 60);
      await talk(b, "Уже рядом");
      const done = await talk(b, "Видим вас"), near = power();
      b.say(done && near < far ? `Издалека рация говорила на ${watt(far)} мВт, рядом хватает ${watt(near)} мВт: батарея садится медленнее, соседям меньше помех. Поиск дороги и SOS всегда идут на полной мощности.` : "Мощность ещё не изменилась: рация ждёт, пока сосед ответит с запасом.");
    }
  },
  {
    title: "Мороз −25 °C",
    about: "батарея проседает, рация работает",
    text: "На морозе растёт внутреннее сопротивление элементов 18650, и напряжение проседает сильнее при каждой передаче.",
    async play(b) {
      b.look("place");
      await b.linked();
      await calm(b, 1, 800);
      for (const n of [1, 2]) await b.act(`${n} celsius -25`);
      await b.wait(2500);
      const done = await talk(b, "У нас минус 25");
      const r = b.state.radios[0];
      b.say(`${done ? "Доставлено. " : ""}Шина 5 В держится на ${b.comma(r.v5, 2)} В, на шине 3,3 В ${b.comma(r.v33, 2)} В. Расход виден на вкладке «Рация».`);
    },
    async leave(b) { for (const n of [1, 2]) await b.act(`${n} celsius 25`); }
  },
  {
    title: "Что внутри MK4-A",
    about: "корпус из CAD-проекта, экран живой",
    text: "Корпус загружен из CAD-проекта. Спереди экран и управление, внутри стакан с датчиком вскрытия, сзади съёмные радиоблок и питание.",
    async play(b) {
      b.shown(1);
      b.open(false);
      b.look("radio");
      await b.linked();
      await b.wait(2600);
      b.open(true);
      b.say("Радиоблок и питание снимаются отдельно. Ключи хранит только плата с экраном, радиоблок видит лишь зашифрованные пакеты.");
    },
    leave: b => b.open(false)
  },
  {
    title: "Плата под напряжением",
    about: "напряжения, затем токи при передаче",
    text: "Каждое отверстие окрашено напряжением. Их считает решатель цепей, сверенный с ngspice.",
    async play(b) {
      b.shown(1);
      b.board("volt");
      b.look("board");
      await b.linked();
      await calm(b, 1, 800);
      await b.wait(4500);
      b.board("amp", true);
      b.say("Обратная сторона: точки бегут по направлению тока. Внизу осциллограф, всплеск на нём появляется при передаче.");
      await b.wait(1500);
      await talk(b, "Смотрим токи");
    },
    leave: b => b.board("volt")
  },
  {
    title: "Капля припоя не там",
    about: "5 В замкнуты на землю",
    text: "Замыкаем соседние отверстия A04 и A05. Прошивка сразу видит новые напряжения.",
    async play(b) {
      b.shown(1);
      b.board("volt", true);
      b.look("board");
      await b.linked();
      await b.wait(1800);
      if (!b.state.shorts.length) await b.act("1 short 3 4");
      await b.until(s => !s.radios[0].on, 10);
      b.say("Преобразователь упёрся в ограничение тока, шина 3,3 В упала, рация погасла. Стенд перебрал 482 ошибки монтажа, все последствия перечислены на вкладке «Проверка».");
    },
    async leave(b) { await b.act("1 repair"); b.board("volt"); }
  },
  {
    title: "Сели обе батареи",
    about: "рация включается как новая",
    text: "Аккумулятор сел, рация погасла. Ключи пока целы: о вскрытии помнит отдельная батарейка CR2032.",
    async play(b) {
      b.shown(1);
      b.open(false);
      b.look("radio");
      await b.linked();
      await b.wait(1800);
      await b.act("1 pack 0");
      await b.wait(3800);
      await b.act("1 remove BT_CR2032");
      b.say("Теперь села и CR2032. Рация больше не может доказать, что её не вскрывали.");
      await b.wait(3800);
      await b.act("1 remove BT_CR2032");
      await b.act("1 pack 1");
      const fresh = await b.until(s => s.radios[0].vault === "new", 12);
      b.say(fresh ? "Поставили свежие батареи, и рация включилась как новая: ни ключей, ни кодов, ни переписки." : "Рация включилась, но сброса не было: датчик ещё не был взведён.");
    },
    async leave(b) { await b.act("1 repair"); await b.act("1 pack 1"); }
  },
  {
    title: "PANIC стирает ключи",
    about: "без вопросов и без PIN",
    text: "Открываем крышку и нажимаем кнопку под ней. Она замыкает датчик на землю, и прошивка видит это напряжение.",
    async play(b) {
      b.shown(1);
      b.open(false);
      b.look("radio");
      await b.linked();
      await b.wait(2200);
      b.lid(1, true);
      await b.wait(1600);
      await b.act("1 panic 1");
      await b.until(s => /ZEROIZE/.test(s.radios[0].lines[2]), 10);
      await b.act("1 panic 0");
      b.say("Ключи и переписка стёрты, экран это подтверждает. Чтобы говорить снова, рации должны заново обменяться ключами.");
    }
  }
];
