import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/ui_components.dart';

/// Only what the firmware really reports and accepts.
class DeviceScreen extends StatelessWidget {
  const DeviceScreen({super.key});

  Future<void> _run(
    BuildContext context,
    Future<String?> command,
    String done,
  ) async {
    final error = await command;
    if (context.mounted) showAppSnackBar(context, error ?? done);
  }

  Future<void> _zeroize(BuildContext context) async {
    final radio = AppControllerScope.of(context).radio;
    final confirmed = await showConfirmation(
      context,
      title: 'Удалить ключи шифрования?',
      message:
          'Рация безвозвратно удалит ключи и сообщения и отключит Wi-Fi. '
          'После этого потребуется задать новые PIN-коды и повторить '
          'сопряжение.',
      confirmLabel: 'Удалить',
      danger: true,
    );
    if (!confirmed) return;
    final error = await radio.zeroize();
    if (error != null && context.mounted) showAppSnackBar(context, error);
  }

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final node = radio.node;
    final status = linkStatusOf(radio);
    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: const MainAppBar(title: 'Рация'),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                StatusChip(label: status.label, tone: status.tone),
                const SizedBox(height: 8),
                Text(status.hint),
              ],
            ),
          ),
          if (node != null) ..._readings(node, stale: !radio.online),
          const SectionHeader('Управление'),
          if (node != null && (node.range == 'near' || node.range == 'far'))
            _RangeControl(node),
          SettingsTile(
            icon: Icons.key_outlined,
            title: node?.e2ee == true ? 'Повторить сопряжение' : 'Сопряжение',
            subtitle: 'Обмен ключами шифрования со второй рацией',
            onTap: () => Navigator.of(context).pushNamed('/pair'),
          ),
          // The firmware does not report the current mode, so a switch could
          // show a wrong position.
          ListTile(
            leading: const Icon(Icons.volume_up_outlined),
            title: const Text('Звук и вибрация рации'),
            subtitle: Wrap(
              spacing: 8,
              children: [
                OutlinedButton(
                  onPressed: () => _run(
                    context,
                    radio.setSilent(silent: false),
                    'Звук и вибрация включены.',
                  ),
                  child: const Text('Включить'),
                ),
                OutlinedButton(
                  onPressed: () => _run(
                    context,
                    radio.setSilent(silent: true),
                    'Звук и вибрация выключены.',
                  ),
                  child: const Text('Выключить'),
                ),
              ],
            ),
          ),
          ListTile(
            leading: const Icon(Icons.notifications_active_outlined),
            title: const Text('Звуковой сигнал'),
            subtitle: const Text('Проверка звука и поиск рации'),
            onTap: () => _run(context, radio.testSignal(), 'Сигнал подан.'),
          ),
          ListTile(
            leading: const Icon(Icons.lock_outline),
            title: const Text('Заблокировать рацию'),
            subtitle: const Text(
              'Скроет переписку и на её экране. Ключи сохранятся, сообщения '
              'будут приниматься',
            ),
            onTap: () async {
              final confirmed = await showConfirmation(
                context,
                title: 'Заблокировать рацию?',
                message: 'Сеанс завершится. Из памяти телефона исчезнут переписка, очередь и метки. Активный SOS продолжится.',
                confirmLabel: 'Заблокировать',
              );
              if (confirmed && context.mounted) {
                await _run(context, radio.lockRadio(), 'Рация заблокирована.');
              }
            },
          ),
          ListTile(
            leading: Icon(
              Icons.delete_forever_outlined,
              color: Theme.of(context).colorScheme.error,
            ),
            title: const Text('Удалить ключи шифрования'),
            subtitle: const Text('Действие необратимо'),
            onTap: () => _zeroize(context),
          ),
        ],
      ),
    );
  }

  List<Widget> _readings(NodeState node, {required bool stale}) => [
    SectionHeader(stale ? 'Последние данные' : 'Состояние'),
    ListTile(
      leading: const Icon(Icons.tag),
      title: const Text('Номер рации'),
      subtitle: Text('${node.node}'),
    ),
    ListTile(
      leading: Icon(
        node.lowBattery
            ? Icons.battery_alert_outlined
            : Icons.battery_std_outlined,
      ),
      title: const Text('Питание'),
      subtitle: Text(
        node.batteryPercent == null
            ? 'Внешнее питание'
            : 'Батарея ${node.batteryPercent}%'
                  '${node.charging ? ', заряжается' : ''}'
                  '${node.lowBattery ? ', низкий заряд' : ''}',
      ),
    ),
    ListTile(
      leading: const Icon(Icons.cell_tower_outlined),
      title: const Text('Радиомодуль'),
      subtitle: Text(node.pod.isEmpty ? 'Не определён' : node.pod),
    ),
    ListTile(
      leading: const Icon(Icons.shield_outlined),
      title: const Text('Датчик вскрытия'),
      subtitle: Text(node.tamper == 'OK' ? 'Не срабатывал' : node.tamper),
    ),
  ];
}

class _RangeControl extends StatelessWidget {
  const _RangeControl(this.node);
  final NodeState node;

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final busy = node.rangeState == 'asking' || node.rangeState == 'checking';
    final label = switch (node.rangeState) {
      'asking' => 'Ждём согласия второй рации…',
      'checking' => 'Проверяем связь на новой дальности…',
      'failed' =>
        'Согласование не удалось. Обе рации остались на прежней дальности.',
      'ok' =>
        node.e2ee
            ? 'Изменение согласуют обе рации.'
            : 'Сначала выполните сопряжение.',
      _ => 'Состояние согласования неизвестно.',
    };
    return ListTile(
      title: const Text('Дальность'),
      subtitle: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Semantics(
            liveRegion: true,
            child: Text(radio.online ? label : 'Нет связи с рацией'),
          ),
          SegmentedButton<String>(
            segments: const [
              ButtonSegment(value: 'near', label: Text('Ближняя')),
              ButtonSegment(value: 'far', label: Text('Дальняя')),
            ],
            selected: {node.range},
            onSelectionChanged:
                !radio.online ||
                    !node.e2ee ||
                    busy ||
                    !const ['ok', 'failed'].contains(node.rangeState)
                ? null
                : (value) async {
                    final error = await radio.setRange(value.single);
                    if (context.mounted && error != null) {
                      showAppSnackBar(context, error);
                    }
                  },
          ),
        ],
      ),
    );
  }
}
