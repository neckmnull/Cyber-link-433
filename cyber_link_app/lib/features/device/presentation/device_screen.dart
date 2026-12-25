import 'dart:async';

import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/device_icon.dart';
import '../../../shared/widgets/scalloped_clipper.dart';
import '../../../shared/widgets/ui_components.dart';
import 'demo_stand_sheet.dart';
import 'phone_tools_screen.dart';

final RegExp _wifiNetChars = RegExp(r'^[A-Za-z0-9_-]+$');

bool isValidWifiSsid(String raw) =>
    raw.isNotEmpty && raw.length <= 24 && _wifiNetChars.hasMatch(raw);

bool isValidWifiPassword(String raw) =>
    raw.isEmpty ||
    (raw.length >= 12 && raw.length <= 32 && _wifiNetChars.hasMatch(raw));

int? parseWifiIdle(String raw) {
  final value = int.tryParse(raw.trim());
  return value != null && value >= 0 && value <= 240 ? value : null;
}

Future<void> eraseKeys(BuildContext context) async {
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

  Future<void> _editWifi(BuildContext context, NodeState node) async {
    final radio = AppControllerScope.of(context).radio;
    final edited = await showDialog<({String ssid, String pass, int idle})>(
      context: context,
      builder: (_) => _WifiSettingsDialog(
        initialSsid: node.wifiSsid ?? '',
        initialIdle: node.wifiIdleMinutes ?? 15,
      ),
    );
    if (edited == null || !context.mounted) return;
    final restart =
        edited.ssid != (node.wifiSsid ?? '') || edited.pass.isNotEmpty;
    final error = await radio.setWifiSettings(
      ssid: edited.ssid,
      password: edited.pass,
      idleMinutes: edited.idle,
    );
    if (!context.mounted) return;
    showAppSnackBar(
      context,
      error ??
          (restart
              ? 'Настройки Wi-Fi сохранены. Подключите телефон к сети рации заново.'
              : 'Настройки Wi-Fi сохранены.'),
    );
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final node = radio.node;
    final status = linkStatusOf(radio);
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: const MainAppBar(title: 'Рация'),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          Card(
            color: colors.primaryContainer,
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(28),
              side: BorderSide(
                color: colors.outlineVariant.withValues(alpha: 0.22),
              ),
            ),
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: DefaultTextStyle.merge(
                style: TextStyle(color: colors.onPrimaryContainer),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  spacing: 10,
                  children: [
                    Row(
                      spacing: 12,
                      children: [
                        ClipPath(
                          clipper: const ScallopedClipper(),
                          child: ColoredBox(
                            color: colors.primary,
                            child: SizedBox.square(
                              dimension: 48,
                              child: Center(
                                child: DeviceIcon(
                                  size: 26,
                                  color: colors.onPrimary,
                                ),
                              ),
                            ),
                          ),
                        ),
                        Expanded(
                          child: Text(
                            node == null ? 'Рация' : 'Рация ${node.name}',
                            style: theme.textTheme.headlineSmall?.copyWith(
                              fontWeight: FontWeight.w500,
                              color: colors.onPrimaryContainer,
                            ),
                          ),
                        ),
                      ],
                    ),
                    Text(
                      status.label,
                      style: const TextStyle(fontWeight: FontWeight.w600),
                    ),
                    Text(status.hint),
                  ],
                ),
              ),
            ),
          ),
          if (node != null) ...[
            const SizedBox(height: 4),
            SettingsGroup(
              title: !radio.online ? 'Последние данные' : 'Состояние',
              rows: _readings(node),
            ),
          ],
          const SizedBox(height: 8),
          SettingsGroup(
            title: 'Инструменты',
            rows: [
              if (controller.settings.advanced)
                SettingsTile(
                  icon: Icons.science_outlined,
                  title: 'Радиолаборатория',
                  subtitle: 'Радиоканал, сжатие, узлы, консоль, защита',
                  onTap: () => Navigator.of(context).pushNamed('/radioLab'),
                ),
              for (final tool in PhoneTool.values)
                SettingsTile(
                  icon: tool.icon,
                  title: tool.title,
                  subtitle: tool.subtitle,
                  onTap: () =>
                      Navigator.of(context)
                          .pushNamed('/phoneTool', arguments: tool),
                ),
              if (controller.stand case final stand?)
                SettingsTile(
                  icon: Icons.compare_arrows,
                  title: 'Стенд двух раций',
                  subtitle: 'Управлять второй, придуманной рацией',
                  onTap: () => showDemoStand(context, stand),
                ),
            ],
          ),
          const SizedBox(height: 8),
          SettingsGroup(
            title: 'Управление',
            rows: [
              if (node != null && (node.range == 'near' || node.range == 'far'))
                _RangeControl(node),
              if (node != null &&
                  (node.wifiSsid != null || node.wifiIdleMinutes != null))
                SettingsTile(
                  icon: Icons.wifi_outlined,
                  title: 'Wi-Fi рации',
                  subtitle: [
                    if (node.wifiSsid != null) node.wifiSsid!,
                    if (node.wifiIdleMinutes != null)
                      node.wifiIdleMinutes == 0
                          ? 'не выключать'
                          : 'выкл. через ${node.wifiIdleMinutes} мин',
                  ].join(' · '),
                  onTap: () => _editWifi(context, node),
                ),
              SettingsTile(
                icon: Icons.key_outlined,
                title: node?.e2ee == true
                    ? 'Повторить сопряжение'
                    : 'Сопряжение',
                subtitle: 'Обмен ключами шифрования со второй рацией',
                onTap: () => Navigator.of(context).pushNamed('/pair'),
              ),
              // The firmware does not report the current mode, so a switch could
              // show a wrong position.
              ListTile(
                contentPadding: const EdgeInsets.symmetric(
                  horizontal: 16,
                  vertical: 6,
                ),
                leading: CircleAvatar(
                  backgroundColor: colors.secondaryContainer,
                  foregroundColor: colors.onSecondaryContainer,
                  child: const Icon(Icons.volume_up_outlined, size: 22),
                ),
                title: const Text('Звук и вибрация рации'),
                subtitle: Padding(
                  padding: const EdgeInsets.only(top: 6),
                  child: Wrap(
                    spacing: 8,
                    runSpacing: 6,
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
              ),
              SettingsTile(
                icon: Icons.notifications_active_outlined,
                title: 'Звуковой сигнал',
                subtitle: 'Проверка звука и поиск рации',
                onTap: () => _run(context, radio.testSignal(), 'Сигнал подан.'),
              ),
              const _BatterySwap(),
              SettingsTile(
                icon: Icons.lock_outline,
                title: 'Заблокировать рацию',
                subtitle:
                    'Скроет переписку и на её экране. Ключи сохранятся, сообщения '
                    'будут приниматься',
                onTap: () async {
                  final confirmed = await showConfirmation(
                    context,
                    title: 'Заблокировать рацию?',
                    message: 'Сеанс завершится. Из памяти телефона исчезнут переписка, очередь и метки. Активный SOS продолжится.',
                    confirmLabel: 'Заблокировать',
                  );
                  if (confirmed && context.mounted) {
                    await _run(
                      context,
                      radio.lockRadio(),
                      'Рация заблокирована.',
                    );
                  }
                },
              ),
              ListTile(
                minTileHeight: 60,
                contentPadding: const EdgeInsets.symmetric(
                  horizontal: 16,
                  vertical: 6,
                ),
                leading: CircleAvatar(
                  backgroundColor: colors.errorContainer,
                  foregroundColor: colors.onErrorContainer,
                  child: const Icon(Icons.delete_forever_outlined, size: 22),
                ),
                title: const Text('Удалить ключи шифрования'),
                subtitle: const Text('Действие необратимо'),
                trailing: const Icon(Icons.chevron_right),
                onTap: () => eraseKeys(context),
              ),
            ],
          ),
        ],
      ),
    );
  }

  List<Widget> _readings(NodeState node) => [
    SettingsTile(
      icon: Icons.tag,
      title: 'Имя рации',
      subtitle: node.name,
      trailing: const SizedBox.shrink(),
    ),
    SettingsTile(
      icon: node.lowBattery
          ? Icons.battery_alert_outlined
          : Icons.battery_std_outlined,
      title: 'Питание',
      subtitle: node.batteryPercent == null
          ? 'Внешнее питание'
          : 'Батарея ${node.batteryPercent}%'
                '${node.charging ? ', заряжается' : ''}'
                '${node.lowBattery ? ', низкий заряд' : ''}',
      trailing: const SizedBox.shrink(),
    ),
    SettingsTile(
      icon: Icons.cell_tower_outlined,
      title: 'Радиомодуль',
      subtitle: node.pod.isEmpty ? 'Не определён' : node.pod,
      trailing: const SizedBox.shrink(),
    ),
    SettingsTile(
      icon: Icons.shield_outlined,
      title: 'Датчик вскрытия',
      subtitle: node.tamper == 'OK' ? 'Не срабатывал' : node.tamper,
      trailing: const SizedBox.shrink(),
    ),
  ];
}

/// Counts the seconds a radio with an ionistor should live without batteries.
class _BatterySwap extends StatefulWidget {
  const _BatterySwap();

  @override
  State<_BatterySwap> createState() => _BatterySwapState();
}

class _BatterySwapState extends State<_BatterySwap> {
  static const _seconds = 20;

  int _left = 0;
  Timer? _timer;

  @override
  void dispose() {
    _timer?.cancel();
    super.dispose();
  }

  void _toggle() {
    _timer?.cancel();
    setState(() => _left = _left > 0 ? 0 : _seconds);
    if (_left == 0) return;
    _timer = Timer.periodic(const Duration(seconds: 1), (timer) {
      setState(() => _left--);
      if (_left == 0) timer.cancel();
    });
  }

  @override
  Widget build(BuildContext context) => SettingsTile(
    icon: Icons.battery_charging_full_outlined,
    title: _left > 0 ? 'Меняйте батарейки: $_left с' : 'Сменить батарейки',
    subtitle: _left > 0
        ? 'Нажмите, когда закончите'
        : 'Отсчёт $_seconds секунд, расчёт для платы с ионистором. Без него '
              'рация сразу выключится',
    trailing: const SizedBox.shrink(),
    onTap: _toggle,
  );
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
      contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
      title: const Text('Дальность'),
      subtitle: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: 8,
        children: [
          Semantics(
            liveRegion: true,
            child: Text(radio.online ? label : 'Нет связи с рацией'),
          ),
          FittedBox(
            fit: BoxFit.scaleDown,
            alignment: AlignmentDirectional.centerStart,
            child: SegmentedButton<String>(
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
          ),
        ],
      ),
    );
  }
}

class _WifiSettingsDialog extends StatefulWidget {
  const _WifiSettingsDialog({
    required this.initialSsid,
    required this.initialIdle,
  });

  final String initialSsid;
  final int initialIdle;

  @override
  State<_WifiSettingsDialog> createState() => _WifiSettingsDialogState();
}

class _WifiSettingsDialogState extends State<_WifiSettingsDialog> {
  late final TextEditingController _ssid = TextEditingController(
    text: widget.initialSsid,
  );
  final TextEditingController _pass = TextEditingController();
  late final TextEditingController _idle = TextEditingController(
    text: '${widget.initialIdle}',
  );
  bool _hidePass = true;

  @override
  void dispose() {
    _ssid.dispose();
    _pass.dispose();
    _idle.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final ssid = _ssid.text;
    final pass = _pass.text;
    final idle = parseWifiIdle(_idle.text);
    final ssidOk = isValidWifiSsid(ssid);
    final passOk = isValidWifiPassword(pass);
    final valid = ssidOk && passOk && idle != null;
    return AlertDialog(
      scrollable: true,
      title: const Text('Wi-Fi рации'),
      content: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: 12,
        children: [
          const Text(
            'Если изменить имя сети или пароль, Wi-Fi рации перезапустится — '
            'телефон придётся подключить заново.',
          ),
          TextField(
            controller: _ssid,
            maxLength: 24,
            autocorrect: false,
            enableSuggestions: false,
            onChanged: (_) => setState(() {}),
            decoration: InputDecoration(
              labelText: 'Имя сети',
              helperText: 'До 24 латинских букв, цифр, - и _',
              errorText: ssid.isEmpty || ssidOk
                  ? null
                  : 'Только латинские буквы, цифры, - и _',
            ),
          ),
          TextField(
            controller: _pass,
            maxLength: 32,
            obscureText: _hidePass,
            autocorrect: false,
            enableSuggestions: false,
            onChanged: (_) => setState(() {}),
            decoration: InputDecoration(
              labelText: 'Новый пароль',
              helperText: 'Пусто — не менять. Или 12–32 знака',
              errorText: passOk
                  ? null
                  : 'От 12 до 32 латинских букв, цифр, - и _',
              suffixIcon: IconButton(
                tooltip: _hidePass ? 'Показать пароль' : 'Скрыть пароль',
                constraints: const BoxConstraints(minWidth: 48, minHeight: 48),
                icon: Icon(
                  _hidePass
                      ? Icons.visibility_outlined
                      : Icons.visibility_off_outlined,
                ),
                onPressed: () => setState(() => _hidePass = !_hidePass),
              ),
            ),
          ),
          TextField(
            controller: _idle,
            keyboardType: TextInputType.number,
            onChanged: (_) => setState(() {}),
            decoration: InputDecoration(
              labelText: 'Выключать без телефона, мин',
              helperText: '0 — никогда, до 240 минут',
              errorText: idle != null ? null : 'Введите число от 0 до 240',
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
              ? () =>
                    Navigator.of(context)
                        .pop((ssid: ssid, pass: pass, idle: idle))
              : null,
          child: const Text('Сохранить'),
        ),
      ],
    );
  }
}
