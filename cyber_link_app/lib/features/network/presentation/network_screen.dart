import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../groups/presentation/group_style.dart';

String _ago(DateTime? time) {
  if (time == null) return 'ещё не было';
  final seconds = DateTime.now().difference(time).inSeconds;
  if (seconds < 5) return 'только что';
  if (seconds < 60) return '$seconds с назад';
  if (seconds < 3600) return '${seconds ~/ 60} мин назад';
  return 'в ${clockTime(time)}';
}

/// What the firmware in this repository does, checked against its source.
const List<(String, bool, String)> _capabilities = [
  ('Переписка с одной рацией', true, 'подтверждение приёма'),
  ('Сопряжение со сверкой кода', true, 'Wi-Fi 2,4 ГГц или радио 433 МГц'),
  ('PIN-код при принуждении', true, 'уничтожает ключи'),
  ('Блокировка рации', true, 'из приложения и из её меню'),
  ('Уровень сигнала RSSI/SNR', true, 'по последнему принятому пакету'),
  ('Удаление ключей', true, 'с отключением Wi-Fi'),
  ('Тихий режим и звуковой сигнал', true, ''),
  ('Несколько собеседников', false, 'прошивка хранит одну вторую рацию'),
  (
    'Передача через другие рации (mesh)',
    true,
    'до 15 раций по пути, обычно до 10',
  ),
  ('Группа', true, 'до 8 раций с общим ключом, на обычной дальности'),
  ('Открытый SOS', true, 'без подтверждения приёма'),
  ('USB и Bluetooth', false, 'нет ответной части в прошивке'),
];

String formatDays(int days) {
  final mod100 = days % 100;
  if (mod100 >= 11 && mod100 <= 14) return '$days дней';
  return switch (days % 10) {
    1 => '$days день',
    2 || 3 || 4 => '$days дня',
    _ => '$days дней',
  };
}

String keyRotationLabel(int days) {
  final singular = days % 10 == 1 && days % 100 != 11;
  return 'Новые ключи ${singular ? 'каждый' : 'каждые'} ${formatDays(days)}';
}

String formatHours(int hours) {
  if (hours >= 48) return formatDays(hours ~/ 24);
  final mod100 = hours % 100;
  if (mod100 >= 11 && mod100 <= 14) return '$hours часов';
  return switch (hours % 10) {
    1 => '$hours час',
    2 || 3 || 4 => '$hours часа',
    _ => '$hours часов',
  };
}

bool isValidCallsign(String raw) {
  final upper = raw.toUpperCase();
  return RegExp(r'^[A-Z0-9/]{3,10}$').hasMatch(upper) &&
      RegExp(r'[A-Z]').hasMatch(upper) &&
      RegExp(r'[0-9]').hasMatch(upper);
}

class NetworkScreen extends StatefulWidget {
  const NetworkScreen({super.key});

  @override
  State<NetworkScreen> createState() => _NetworkScreenState();
}

class _NetworkScreenState extends State<NetworkScreen> {
  List<int?>? _ping;
  bool _pinging = false;
  bool _resuming = false;

  /// While the finger is on the slider; the radio is told once at the end.
  int? _hopLimit;
  int? _keyDays;
  late final Timer _clock;

  @override
  void initState() {
    super.initState();
    // The radio notifies only about changes; "5 s ago" ages by itself.
    _clock = Timer.periodic(const Duration(seconds: 1), (_) => setState(() {}));
  }

  @override
  void dispose() {
    _clock.cancel();
    super.dispose();
  }

  Future<void> _runPing(RadioBackend radio) async {
    setState(() => _pinging = true);
    final result = await radio.ping();
    if (mounted) {
      setState(() {
        _ping = result;
        _pinging = false;
      });
    }
  }

  Future<void> _toggleCallsign(RadioBackend radio, bool on) async {
    if (!on) {
      final error = await radio.setCallsign('');
      if (error != null && mounted) showAppSnackBar(context, error);
      return;
    }
    final entered = await showDialog<String>(
      context: context,
      builder: (_) => const _CallsignDialog(),
    );
    if (entered == null || !mounted) return;
    final error = await radio.setCallsign(entered);
    if (error != null && mounted) showAppSnackBar(context, error);
  }

  String _report(AppController controller) {
    final radio = controller.radio;
    final node = radio.node;
    return [
      'Отчёт Cyber-Link, ${DateTime.now().toIso8601String()}',
      'Тексты сообщений, PIN-коды и ключи в отчёт не входят.',
      'Связь: ${linkStatusOf(radio).label}',
      'Опросов: успешно ${radio.pollsOk}, без ответа ${radio.pollsFailed}, '
          'последний отклик ${radio.rttMs ?? '-'} мс',
      if (node != null) ...[
        'Рация ${node.name}, хранилище ${node.vault.name}, '
            'сигнал ${node.rssi ?? '-'} дБм / ${node.snr ?? '-'} дБ',
        'Канал: ${node.e2ee ? 'установлен' : 'нет'}, модуль ${node.pod}, MTU ${node.mtu}',
        if (node.relay != null)
          'Mesh: раций по пути ${node.hops}, переслано чужих ${node.relayed}, '
              '${node.relay! ? 'пересылает' : 'не пересылает'}',
        'Датчик вскрытия: ${node.tamper}, батарея ${node.batteryPercent ?? 'нет'}',
      ],
      'Доверие: ${controller.peerTrust.label}',
      'Очередь: ${radio.queueCount}',
      '',
      for (final e in radio.events)
        '${clockTime(e.time)} ${e.warning ? '!' : ' '} ${e.text}',
    ].join('\n');
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final node = radio.node;
    final status = linkStatusOf(radio);
    final trust = controller.peerTrust;
    final pending = [
      for (final m in radio.allMessages)
        if (!m.incoming && m.status != MessageStatus.delivered) m,
    ];
    final lastPersonal = radio.messages.lastOrNull;
    final lastPersonalFailed =
        lastPersonal != null &&
        !lastPersonal.incoming &&
        (lastPersonal.status == MessageStatus.failed ||
            lastPersonal.status == MessageStatus.unknown);
    final showResume =
        radio.online &&
        radio.session == SessionState.active &&
        node != null &&
        node.vault == VaultState.armed &&
        (node.resuming || (node.peerKey.isNotEmpty && lastPersonalFailed));
    final ping = _ping;
    final answered = ping?.whereType<int>().toList() ?? const <int>[];

    return Scaffold(
      appBar: AppBar(
        title: const Text('Сеть'),
        actions: [
          IconButton(
            tooltip: 'Скопировать отчёт',
            icon: const Icon(Icons.content_copy_outlined),
            onPressed: () {
              Clipboard.setData(ClipboardData(text: _report(controller)));
              showAppSnackBar(
                context,
                'Отчёт скопирован, без текстов сообщений.',
              );
            },
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
            child: StatusChip(label: status.label, tone: status.tone),
          ),
          const SectionHeader('Связь с рацией'),
          ListTile(
            leading: const Icon(Icons.wifi_tethering),
            title: Text('Последний ответ ${_ago(radio.lastPoll)}'),
            subtitle: Text(
              'Отклик ${radio.rttMs ?? '—'} мс · ответов ${radio.pollsOk}, '
              'без ответа ${radio.pollsFailed}',
            ),
          ),
          const SectionHeader('Вторая рация'),
          ListTile(
            leading: Icon(
              trust == PeerTrust.verified
                  ? Icons.verified_user_outlined
                  : Icons.gpp_maybe_outlined,
            ),
            title: Text(controller.peerName),
            subtitle: Text('${trust.label} · ${status.label}'),
            trailing: const Icon(Icons.chevron_right),
            onTap: () => Navigator.of(context).pushNamed('/contacts'),
          ),
          ListTile(
            leading: const Icon(Icons.signal_cellular_alt),
            title: const Text('Уровень сигнала'),
            subtitle: Text(
              node?.rssi == null
                  ? 'Появится после первого принятого пакета'
                  : 'RSSI ${node!.rssi} дБм · SNR ${node.snr ?? '—'} дБ, последний '
                        'пакет',
            ),
          ),
          if (showResume)
            if (node.resuming)
              const ListTile(
                minTileHeight: 56,
                leading: SizedBox(
                  width: 24,
                  height: 24,
                  child: CircularProgressIndicator(strokeWidth: 2),
                ),
                title: Text('Идёт поиск второй рации…'),
                subtitle: Text('Восстанавливаем связь с прежней рацией'),
              )
            else
              Padding(
                padding: const EdgeInsets.fromLTRB(16, 4, 16, 8),
                child: Align(
                  alignment: AlignmentDirectional.centerStart,
                  child: FilledButton.tonalIcon(
                    style: FilledButton.styleFrom(
                      minimumSize: const Size(48, 48),
                    ),
                    icon: const Icon(Icons.sync),
                    label: const Text('Восстановить связь'),
                    onPressed: _resuming
                        ? null
                        : () async {
                            setState(() => _resuming = true);
                            final error = await radio.resumeLink();
                            if (!context.mounted) return;
                            setState(() => _resuming = false);
                            if (error != null) showAppSnackBar(context, error);
                          },
                  ),
                ),
              ),
          SectionHeader('Очередь (${pending.length})'),
          SwitchListTile(
            secondary: const Icon(Icons.pause_circle_outline),
            title: const Text('Придержать отправку'),
            subtitle: const Text(
              'Сообщения ждут в телефоне. SOS уходит всё равно',
            ),
            value: radio.holding,
            onChanged: (on) => radio.holding = on,
          ),
          if (pending.isEmpty) const ListTile(title: Text('Очередь пуста')),
          if (radio.queueCount > 1)
            ListTile(
              leading: const Icon(Icons.delete_sweep_outlined),
              title: const Text('Очистить очередь'),
              onTap: () async {
                final confirmed = await showConfirmation(
                  context,
                  title: 'Очистить очередь?',
                  message: 'Сообщения, которые ещё не ушли, удалятся.',
                  confirmLabel: 'Очистить',
                  danger: true,
                );
                if (confirmed) radio.clearQueue();
              },
            ),
          for (final m in pending)
            ListTile(
              leading: Icon(switch (m.status) {
                MessageStatus.queued => Icons.schedule,
                MessageStatus.transmitting => Icons.cell_tower,
                MessageStatus.partial => Icons.timelapse,
                MessageStatus.unknown => Icons.help_outline,
                _ => Icons.error_outline,
              }),
              title: Text(
                m.preview,
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
              ),
              subtitle: Text(
                '${m.group ? groupStatusDisplay(m).semantics : m.status.label}'
                ' · ${messageTime(m)}',
              ),
              trailing: switch (m.status) {
                MessageStatus.queued => IconButton(
                  tooltip: 'Убрать из очереди',
                  icon: const Icon(Icons.close),
                  onPressed: () => radio.cancel(m.id),
                ),
                _ when m.status.canRetry => IconButton(
                  tooltip: 'Повторить отправку',
                  icon: const Icon(Icons.refresh),
                  onPressed: () => radio.retry(m.id),
                ),
                _ => null,
              },
            ),
          const SectionHeader('Проверка связи'),
          ListTile(
            leading: const Icon(Icons.speed),
            title: Text(
              ping == null
                  ? 'Проверить: пять запросов к рации'
                  : 'Ответов ${answered.length} из ${ping.length}',
            ),
            subtitle: ping == null || answered.isEmpty
                ? const Text('Проверяется связь телефона с рацией, не эфир')
                : Text(
                    'мин ${answered.reduce((a, b) => a < b ? a : b)} мс · '
                    'сред ${answered.reduce((a, b) => a + b) ~/ answered.length} мс · '
                    'макс ${answered.reduce((a, b) => a > b ? a : b)} мс',
                  ),
            trailing: _pinging
                ? const SizedBox(
                    width: 24,
                    height: 24,
                    child: CircularProgressIndicator(strokeWidth: 2),
                  )
                : const Icon(Icons.refresh),
            // The whole row: a button beside the text left it no room at 200 %.
            onTap: _pinging ? null : () => _runPing(radio),
          ),
          if (node?.relay != null) ...[
            const SectionHeader('Сеть через другие рации'),
            ListTile(
              leading: const Icon(Icons.route_outlined),
              title: Text(switch (node!.hops) {
                _ when node.lastRxSeconds == null => 'Путь пока неизвестен',
                0 => 'Рации слышат друг друга напрямую',
                1 => 'Сообщения идут через 1 рацию',
                final n => 'Сообщения идут через $n рации',
              }),
              subtitle: const Text('По последнему принятому пакету'),
            ),
            SwitchListTile(
              secondary: const Icon(Icons.hub_outlined),
              title: const Text('Помогать соседям'),
              subtitle: Text(
                'Пересылать чужие зашифрованные пакеты. '
                'Переслано: ${node.relayed}',
              ),
              value: node.relay!,
              onChanged: (on) async {
                final error = await radio.setRelay(on: on);
                if (error != null && context.mounted) {
                  showAppSnackBar(context, error);
                }
              },
            ),
            ListTile(
              leading: const Icon(Icons.linear_scale),
              title: Text('Раций по пути: до ${_hopLimit ?? node.hopLimit}'),
              subtitle: const Text(
                'Больше раций, дальше доходит, но дольше. '
                'На обеих рациях поставьте одинаково.',
              ),
            ),
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 20),
              child: Slider(
                value: (_hopLimit ?? node.hopLimit).toDouble(),
                min: 1,
                max: 15,
                divisions: 14,
                label: '${_hopLimit ?? node.hopLimit}',
                onChanged: (value) => setState(() => _hopLimit = value.round()),
                onChangeEnd: (value) async {
                  final error = await radio.setHopLimit(value.round());
                  if (!context.mounted) return;
                  setState(() => _hopLimit = null);
                  if (error != null) showAppSnackBar(context, error);
                },
              ),
            ),
          ],
          const SectionHeader('Возможности прошивки'),
          for (final (name, works, note) in _capabilities)
            ListTile(
              dense: true,
              leading: Icon(works ? Icons.check : Icons.block),
              title: Text(name),
              subtitle: Text(
                [
                  works ? 'Работает' : 'Не поддерживается',
                  if (note.isNotEmpty) note,
                ].join(' · '),
              ),
            ),
          if (node?.callsign case final callsign?) ...[
            const SectionHeader('Режим позывного'),
            SwitchListTile(
              secondary: const Icon(Icons.cell_tower_outlined),
              title: Text(
                callsign.isEmpty
                    ? 'Открытая передача 1 Вт'
                    : 'Позывной $callsign',
              ),
              subtitle: Text(
                callsign.isEmpty
                    ? 'Обычный режим${node!.powerMw != null ? ' · ${node.powerMw} мВт' : ''}, сообщения зашифрованы'
                    : 'Мощность ${node!.powerMw == 1000 ? '1 Вт' : '${node.powerMw ?? 1000} мВт'}, без шифрования',
              ),
              value: callsign.isNotEmpty,
              onChanged: (on) => _toggleCallsign(radio, on),
            ),
          ],
          if (node?.keyDays case final radioKeyDays?) ...[
            const SectionHeader('Ключи переписки'),
            ListTile(
              leading: const Icon(Icons.key_outlined),
              title: Text(keyRotationLabel(_keyDays ?? radioKeyDays)),
            ),
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 20),
              child: Slider(
                value: (_keyDays ?? radioKeyDays).clamp(1, 30).toDouble(),
                min: 1,
                max: 30,
                divisions: 29,
                label: formatDays(_keyDays ?? radioKeyDays),
                onChanged: (value) => setState(() => _keyDays = value.round()),
                onChangeEnd: (value) async {
                  final error = await radio.setKeyDays(value.round());
                  if (!context.mounted) return;
                  setState(() => _keyDays = null);
                  if (error != null) showAppSnackBar(context, error);
                },
              ),
            ),
            if (node!.keyAgeHours case final age?)
              Padding(
                padding: const EdgeInsets.fromLTRB(20, 4, 20, 4),
                child: Text('Возраст ключей: ${formatHours(age)}'),
              ),
            const Padding(
              padding: EdgeInsets.fromLTRB(20, 4, 20, 8),
              child: Text(
                'Ключи и переписка хранятся в рации в зашифрованном виде, '
                'в том числе без карты памяти.',
              ),
            ),
          ],
          SectionHeader('Журнал событий (${radio.events.length})'),
          if (radio.events.isEmpty)
            const ListTile(title: Text('Событий пока нет')),
          for (final e in radio.events.take(50))
            ListTile(
              dense: true,
              leading: Icon(
                e.warning ? Icons.warning_amber : Icons.circle_outlined,
                size: 18,
                color: e.warning
                    ? Theme.of(context).colorScheme.tertiary
                    : null,
              ),
              title: Text(e.text),
              trailing: Text(clockTime(e.time)),
            ),
          const Padding(
            padding: EdgeInsets.all(16),
            child: Text(
              'Журнал хранится только в памяти и очищается при завершении сеанса. '
              'Тексты сообщений в него не попадают.',
            ),
          ),
        ],
      ),
    );
  }
}

class _CallsignDialog extends StatefulWidget {
  const _CallsignDialog();

  @override
  State<_CallsignDialog> createState() => _CallsignDialogState();
}

class _CallsignDialogState extends State<_CallsignDialog> {
  final TextEditingController _controller = TextEditingController();

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final valid = isValidCallsign(_controller.text);
    return AlertDialog(
      scrollable: true,
      title: const Text('Включить режим позывного'),
      content: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const Text(
            'Мощность 1 Вт вместо 10 мВт. Для радиолюбителей с позывным. '
            'Шифровать в этом режиме нельзя: сообщения сможет прочитать любой, '
            'позывной уходит в эфир.',
          ),
          const SizedBox(height: 16),
          TextField(
            controller: _controller,
            autofocus: true,
            autocorrect: false,
            enableSuggestions: false,
            textCapitalization: TextCapitalization.characters,
            onChanged: (_) => setState(() {}),
            decoration: const InputDecoration(
              labelText: 'Позывной',
              helperText: 'Латинские буквы, цифры и «/», 3–10 знаков',
            ),
          ),
        ],
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Отмена'),
        ),
        FilledButton(
          onPressed: valid
              ? () => Navigator.of(context).pop(_controller.text.toUpperCase())
              : null,
          child: const Text('Включить'),
        ),
      ],
    );
  }
}
