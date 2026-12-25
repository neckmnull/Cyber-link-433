import 'dart:convert';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/acoustic_modem.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../core/backend/radio_math.dart';
import '../../../core/geo.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../network/presentation/network_screen.dart' show formatHours;
import 'device_screen.dart' show eraseKeys;

/// Opened by "Расширенные настройки": what the radio says about itself and the
/// arithmetic of the radio link.
class RadioLabScreen extends StatelessWidget {
  const RadioLabScreen({super.key});

  static const _tabs = <(String, Widget)>[
    ('Радиоканал', _ChannelLab()),
    ('Сжатие', _CompressionLab()),
    ('Узлы сети', _MeshLab()),
    ('Консоль', _ConsoleLab()),
    ('Защита', _VaultLab()),
  ];

  @override
  Widget build(BuildContext context) => DefaultTabController(
    length: _tabs.length,
    child: Scaffold(
      appBar: AppBar(
        title: const Text('Радиолаборатория'),
        bottom: TabBar(
          isScrollable: true,
          tabAlignment: TabAlignment.start,
          tabs: [for (final (title, _) in _tabs) Tab(text: title)],
        ),
      ),
      body: TabBarView(children: [for (final (_, lab) in _tabs) lab]),
    ),
  );
}

/// A name and a value; they stand under each other when the text is large.
class _Reading extends StatelessWidget {
  const _Reading(this.name, this.value);

  final String name;
  final Object? value;

  @override
  Widget build(BuildContext context) => Padding(
    padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
    child: Wrap(
      alignment: WrapAlignment.spaceBetween,
      spacing: 16,
      children: [
        Text(name),
        Text(
          '${value ?? 'нет данных'}',
          style: const TextStyle(fontWeight: FontWeight.w700),
        ),
      ],
    ),
  );
}

class _Note extends StatelessWidget {
  const _Note(this.text);

  final String text;

  @override
  Widget build(BuildContext context) => Padding(
    padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
    child: Text(text, style: Theme.of(context).textTheme.bodySmall),
  );
}

// ------------------------------------------------------------------- channel

class _ChannelLab extends StatefulWidget {
  const _ChannelLab();

  @override
  State<_ChannelLab> createState() => _ChannelLabState();
}

class _ChannelLabState extends State<_ChannelLab> {
  int _sf = 7;
  double _bytes = 32;
  double _km = 3;
  double _gain = 0;

  Widget _slider(
    String label,
    double value,
    double min,
    double max,
    ValueChanged<double> change,
  ) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    children: [
      Padding(
        padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
        child: Text(label),
      ),
      Slider(
        value: value,
        min: min,
        max: max,
        onChanged: (v) => setState(() => change(v)),
      ),
    ],
  );

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final node = radio.online ? radio.node : null;
    final power = node?.powerMw ?? 10;
    final budget = linkBudget(
      km: _km,
      sf: _sf,
      powerDbm: power == 1000 ? 30 : 10,
      gainDb: _gain,
    );
    return ListView(
      padding: const EdgeInsets.only(bottom: 24),
      children: [
        const SectionHeader('Паспорт радиоканала'),
        const _Reading('Частота', '433,175 МГц, полоса 125 кГц'),
        _Reading(
          'Режим',
          node == null
              ? null
              : 'SF${node.spreadingFactor}, '
                    '${node.range == 'far' ? 'дальний' : 'обычный'}',
        ),
        _Reading(
          'Сигнал RSSI',
          node?.rssi == null ? null : '${node!.rssi} дБм',
        ),
        _Reading(
          'Сигнал к шуму SNR',
          node?.snr == null ? null : '${node!.snr} дБ',
        ),
        _Reading(
          'Последний пакет',
          node?.lastRxSeconds == null ? null : '${node!.lastRxSeconds} с назад',
        ),
        _Reading('Мощность', node?.powerMw == null ? null : '$power мВт'),
        _Reading('Радиомодуль', node?.pod),
        _Reading('Пакет', node == null ? null : 'до ${node.mtu} байт'),
        const SectionHeader('Расчёт'),
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 16),
          child: Wrap(
            spacing: 8,
            children: [
              for (final sf in kSensitivity.keys)
                ChoiceChip(
                  label: Text('SF$sf'),
                  selected: _sf == sf,
                  onSelected: (_) => setState(() => _sf = sf),
                ),
            ],
          ),
        ),
        const _Note('Рация работает на SF7 и SF9, остальные для сравнения.'),
        _slider(
          'Текст ${_bytes.round()} байт',
          _bytes,
          1,
          200,
          (v) => _bytes = v,
        ),
        _Reading(
          'Время в эфире',
          '${airtimeMs(_bytes.round() + kPacketOverhead, _sf).round()} мс',
        ),
        _slider('Расстояние ${decimal(_km)} км', _km, .1, 30, (v) => _km = v),
        _slider(
          'Обе антенны вместе ${_gain.round()} дБи',
          _gain,
          -6,
          12,
          (v) => _gain = v,
        ),
        _Reading('Дойдёт сигнал', '${decimal(budget.received)} дБм'),
        _Reading('Приёмник слышит от', '${decimal(kSensitivity[_sf]!)} дБм'),
        _Reading(
          'Запас',
          '${budget.margin >= 0 ? '+' : ''}${decimal(budget.margin)} дБ',
        ),
        const _Note(
          'Расчёт для прямой видимости с горы на гору. Над ровной землёй на '
          'высоте роста сигнал намного слабее: по расчёту обычный режим '
          'кончается примерно на 3,5 км.',
        ),
      ],
    );
  }
}

// --------------------------------------------------------------- compression

class _CompressionLab extends StatefulWidget {
  const _CompressionLab();

  @override
  State<_CompressionLab> createState() => _CompressionLabState();
}

class _CompressionLabState extends State<_CompressionLab> {
  String _text = 'Встречаемся у ретранслятора на хребте в 18:00';

  @override
  Widget build(BuildContext context) {
    final raw = utf8.encode(_text).length;
    final radio = radioTextBytes(_text);
    final sound = compressRadioText(_text);
    String air(int sf) =>
        '${airtimeMs(radio + kPacketOverhead, sf).round()} мс';
    return ListView(
      padding: const EdgeInsets.only(bottom: 24),
      children: [
        Padding(
          padding: const EdgeInsets.all(16),
          child: TextFormField(
            initialValue: _text,
            maxLength: 200,
            minLines: 2,
            maxLines: 4,
            decoration: const InputDecoration(labelText: 'Текст сообщения'),
            onChanged: (value) => setState(() => _text = value),
          ),
        ),
        _Reading('Как есть, UTF-8', '$raw байт'),
        _Reading('Рация передаст', 'не больше $radio байт'),
        _Reading('Время в эфире, SF7', air(7)),
        _Reading('Время в эфире, SF9', air(9)),
        const _Note(
          'Рация пишет русскую букву одним байтом, а слово, которое знают обе '
          'рации, двумя или тремя. Поэтому на деле выходит ещё короче.',
        ),
        const SectionHeader('Звуковой модем'),
        _Reading(
          const ['Без сжатия', 'CL-RU', 'Smaz-RU'][sound.first],
          '${sound.length} байт',
        ),
        _Reading(
          'Контрольная сумма CRC-16',
          radioCrc16(sound).toRadixString(16).padLeft(4, '0').toUpperCase(),
        ),
        _Reading(
          'Распаковано обратно',
          decompressRadioText(sound) == _text ? 'совпадает' : 'не совпадает',
        ),
      ],
    );
  }
}

// ---------------------------------------------------------------------- mesh

class _MeshLab extends StatelessWidget {
  const _MeshLab();

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final node = controller.radio.online ? controller.radio.node : null;
    if (node == null) return const _NoRadio();
    String heard(int? seconds) =>
        seconds == null ? 'ещё не слышали' : 'слышали $seconds с назад';
    return ListView(
      padding: const EdgeInsets.only(bottom: 24),
      children: [
        ListTile(
          leading: const Icon(Icons.radio_outlined),
          title: Text('Моя рация ${node.name}'),
          subtitle: Text(switch (node.relay) {
            true => 'Пересылает чужие пакеты, уже ${node.relayed}',
            false => 'Чужие пакеты не пересылает',
            null => 'Радиомодуль не умеет пересылать',
          }),
        ),
        ListTile(
          leading: const Icon(Icons.person_outline),
          title: Text(controller.peerName),
          subtitle: Text(
            node.e2ee
                ? [
                    heard(node.lastRxSeconds),
                    if (node.lastRxSeconds != null)
                      node.hops == 0
                          ? 'напрямую'
                          : 'раций по пути ${node.hops}',
                    if (node.rssi case final rssi?) 'сигнал $rssi дБм',
                  ].join(' · ')
                : 'Сопряжения нет',
          ),
        ),
        if (node.group case final group?)
          for (final m in group.members)
            if (m.index != group.me)
              ListTile(
                leading: const Icon(Icons.group_outlined),
                title: Text(m.name),
                subtitle: Text(
                  'Группа ${group.name} · ${heard(m.lastSeenSeconds)}',
                ),
              ),
        const _Note(
          'Рация показывает только тех, с кем связана. Чужие пакеты она '
          'пересылает, не зная, от кого они.',
        ),
      ],
    );
  }
}

class _NoRadio extends StatelessWidget {
  const _NoRadio();

  @override
  Widget build(BuildContext context) => const EmptyState(
    icon: Icons.wifi_off_outlined,
    title: 'Нет связи с рацией',
    message: 'Включите Wi-Fi на рации и подключите к нему телефон.',
  );
}

// ------------------------------------------------------------------- console

class _ConsoleLab extends StatefulWidget {
  const _ConsoleLab();

  @override
  State<_ConsoleLab> createState() => _ConsoleLabState();
}

class _ConsoleLabState extends State<_ConsoleLab>
    with AutomaticKeepAliveClientMixin<_ConsoleLab> {
  static const _help =
      '/status · /ping · /mesh · /sf 7|9 · /hops 1–15 · /relay on|off · '
      '/tamper · /gps · /compress <текст> · /clear';

  final _input = TextEditingController();
  List<String> _log = const ['Введите /help'];

  @override
  bool get wantKeepAlive => true;

  @override
  void dispose() {
    _input.dispose();
    super.dispose();
  }

  Future<void> _run(String input) async {
    final text = input.trim();
    if (text.isEmpty) return;
    _input.clear();
    if (text == '/clear') return setState(() => _log = const []);
    final answer = await _answer(AppControllerScope.of(context), text);
    if (!mounted) return;
    setState(() => _log = ['> $text', answer, ..._log].take(60).toList());
  }

  Future<String> _answer(AppController controller, String text) async {
    final radio = controller.radio;
    final node = radio.node;
    final space = text.indexOf(' ');
    final command = space < 0 ? text : text.substring(0, space);
    final value = space < 0 ? '' : text.substring(space + 1).trim();
    String done(String? error) => error ?? 'Рация приняла команду';
    if (command == '/help') return _help;
    if (command == '/compress') {
      return value.isEmpty
          ? 'Напишите текст после команды'
          : 'UTF-8 ${utf8.encode(value).length} байт, рация передаст не '
                'больше ${radioTextBytes(value)}';
    }
    if (command == '/gps') {
      return await controller.findMe() ??
          '${controller.here!.coordinates} ±${controller.here!.accuracyMeters} м '
              '(телефон, в рации GPS нет)';
    }
    if (node == null || !radio.online) return 'Нет связи с рацией';
    switch (command) {
      case '/status':
        return 'Рация ${node.name} · хранилище ${node.vault.name} · '
            '${node.batteryPercent == null ? 'внешнее питание' : 'батарея ${node.batteryPercent}%'} · '
            '${linkStatusOf(radio).label}';
      case '/ping':
        final times = (await radio.ping()).whereType<int>().toList();
        return times.isEmpty
            ? 'Рация не ответила'
            : 'Ответов ${times.length} из 5, '
                  'в среднем ${times.reduce((a, b) => a + b) ~/ times.length} мс '
                  '(Wi-Fi, не эфир)';
      case '/mesh':
        return node.lastRxSeconds == null
            ? 'Вторую рацию ещё не слышали'
            : 'Раций по пути ${node.hops}, предел ${node.hopLimit}, '
                  'переслано чужих ${node.relayed}';
      case '/tamper':
        return 'Датчик вскрытия: ${node.tamper}';
      case '/sf' when value == '7' || value == '9':
        return done(await radio.setRange(value == '9' ? 'far' : 'near'));
      case '/hops'
          when (int.tryParse(value) ?? 0) >= 1 && int.parse(value) <= 15:
        return done(await radio.setHopLimit(int.parse(value)));
      case '/relay' when value == 'on' || value == 'off':
        return done(await radio.setRelay(on: value == 'on'));
      default:
        return 'Не понимаю. $_help';
    }
  }

  @override
  Widget build(BuildContext context) {
    super.build(context);
    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        TextField(
          controller: _input,
          autocorrect: false,
          enableSuggestions: false,
          onSubmitted: _run,
          decoration: InputDecoration(
            labelText: 'Команда',
            suffixIcon: IconButton(
              tooltip: 'Выполнить',
              icon: const Icon(Icons.send_outlined),
              onPressed: () => _run(_input.text),
            ),
          ),
        ),
        const SizedBox(height: 12),
        for (final line in _log)
          Padding(
            padding: const EdgeInsets.only(bottom: 6),
            child: SelectableText(
              line,
              style: const TextStyle(fontFamily: 'monospace'),
            ),
          ),
      ],
    );
  }
}

// --------------------------------------------------------------------- vault

class _VaultLab extends StatelessWidget {
  const _VaultLab();

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final RadioBackend radio = controller.radio;
    final node = radio.online ? radio.node : null;
    if (node == null) return const _NoRadio();
    return ListView(
      padding: const EdgeInsets.only(bottom: 24),
      children: [
        const SectionHeader('Датчик вскрытия'),
        _Reading(
          'Состояние',
          node.tamper == 'OK' ? 'не срабатывал' : node.tamper,
        ),
        _Reading(
          'Батарея',
          node.batteryPercent == null
              ? 'внешнее питание'
              : [
                  '${node.batteryPercent}%',
                  if (node.batteryMv case final mv?) '$mv мВ',
                ].join(', '),
        ),
        const SectionHeader('Ключи'),
        _Reading('Хранилище', switch (node.vault) {
          VaultState.uninitialized => 'ключей нет',
          VaultState.locked => 'закрыто',
          VaultState.armed => 'открыто',
          VaultState.zeroized => 'ключи удалены',
        }),
        _Reading('Канал', node.e2ee ? 'зашифрован' : 'не установлен'),
        _Reading('Собеседник', controller.peerTrust.label.toLowerCase()),
        if (node.peerKey.isNotEmpty) _Reading('Отпечаток ключа', node.peerKey),
        if (node.keyAgeHours case final age?)
          _Reading('Возраст ключей', formatHours(age)),
        if (node.keyDays case final days?)
          _Reading('Смена ключей', 'раз в $days дн.'),
        Padding(
          padding: const EdgeInsets.all(16),
          child: Align(
            alignment: AlignmentDirectional.centerStart,
            child: OutlinedButton.icon(
              style: OutlinedButton.styleFrom(
                foregroundColor: Theme.of(context).colorScheme.error,
              ),
              icon: const Icon(Icons.delete_forever_outlined),
              label: const Text('Удалить ключи шифрования'),
              onPressed: () => eraseKeys(context),
            ),
          ),
        ),
      ],
    );
  }
}
