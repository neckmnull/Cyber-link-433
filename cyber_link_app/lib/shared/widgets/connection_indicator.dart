import 'package:flutter/material.dart';

import '../../app/state/app_controller.dart';
import '../../core/backend/radio_backend.dart';
import 'status_tone.dart';
import 'ui_components.dart';

typedef LinkStatus = ({String label, String hint, StatusTone tone});

LinkStatus linkStatusOf(RadioBackend radio) {
  if (!radio.online) {
    return (
      label: 'Нет связи с рацией',
      hint:
          'Включите Wi-Fi на рации и подключите к нему телефон. '
          'Сообщения подождут в очереди.',
      tone: StatusTone.danger,
    );
  }
  if (radio.node?.e2ee != true) {
    return (
      label: 'Сопряжение не выполнено',
      hint: 'Выполните сопряжение со второй рацией, чтобы обмениваться сообщениями.',
      tone: StatusTone.warning,
    );
  }
  final age = radio.node?.lastRxSeconds;
  final recent = age != null && age < 120;
  return (
    label: age == null
        ? 'Ещё не слышали'
        : recent
        ? 'На связи'
        : 'Слышали ${age ~/ 60} мин назад',
    hint:
        'Учитываются только подтверждённые пакеты от второй рации. '
        'Открытые сигналы SOS не учитываются.',
    tone: recent ? StatusTone.success : StatusTone.warning,
  );
}

/// Top strip showing only confirmed state and battery reported by the radio.
class RadioStatusBar extends StatelessWidget {
  const RadioStatusBar({super.key});

  @override
  Widget build(BuildContext context) {
    final app = AppControllerScope.of(context);
    final radio = app.radio;
    final active = radio.session == SessionState.active;
    final node = active && radio.online ? radio.node : null;
    final battery = node?.batteryPercent;
    final validBattery = battery != null && battery >= 0 && battery <= 100
        ? battery
        : null;
    final batteryText = validBattery == null
        ? 'Заряд: нет данных'
        : 'Рация $validBattery%';
    final channelText = !radio.online || node == null
        ? 'Эфир: нет данных'
        : !node.e2ee
        ? 'Без сопряжения'
        : (node.callsign != null && node.callsign!.isNotEmpty)
        ? 'Открыто · ${node.callsign}'
        : 'Канал защищён';
    final linkText = radio.online ? 'Wi-Fi' : 'Нет связи';

    final colors = Theme.of(context).colorScheme;
    final ink = colors.onSurface;
    final iconSize = app.settings.largeTargets ? 20.0 : 16.0;

    Widget item(IconData icon, String text) => Row(
      mainAxisSize: MainAxisSize.min,
      spacing: 5,
      children: [
        Icon(icon, size: iconSize, color: ink),
        Flexible(
          child: Text(
            text,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: Theme.of(context).textTheme.labelMedium
                ?.copyWith(color: ink, fontWeight: FontWeight.w600),
          ),
        ),
      ],
    );

    return Semantics(
      button: true,
      label: '$batteryText. $channelText. $linkText. Подробнее',
      child: Material(
        color: colors.surfaceContainerHigh,
        child: InkWell(
          onTap: () => showConnectionSheet(context),
          child: ConstrainedBox(
            constraints: const BoxConstraints(minHeight: 48),
            child: Padding(
              padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 8),
              child: Align(
                alignment: Alignment.centerLeft,
                child: SizedBox(
                  width: double.infinity,
                  child: Wrap(
                    alignment: WrapAlignment.spaceBetween,
                    crossAxisAlignment: WrapCrossAlignment.center,
                    spacing: 10,
                    runSpacing: 4,
                    children: [
                      item(
                        validBattery == null
                            ? Icons.battery_unknown_rounded
                            : node?.charging == true
                            ? Icons.battery_charging_full_rounded
                            : validBattery <= 15
                            ? Icons.battery_alert_rounded
                            : validBattery <= 35
                            ? Icons.battery_2_bar
                            : validBattery <= 65
                            ? Icons.battery_4_bar
                            : validBattery < 95
                            ? Icons.battery_6_bar
                            : Icons.battery_full,
                        batteryText,
                      ),
                      item(
                        !radio.online || node == null
                            ? Icons.portable_wifi_off_rounded
                            : !node.e2ee
                            ? Icons.key_off_outlined
                            : (node.callsign != null &&
                                  node.callsign!.isNotEmpty)
                            ? Icons.lock_open_rounded
                            : Icons.cell_tower_rounded,
                        channelText,
                      ),
                      item(
                        radio.online ? Icons.link : Icons.link_off,
                        linkText,
                      ),
                    ],
                  ),
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }

  static void showConnectionSheet(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (context) {
        final app = AppControllerScope.of(context);
        final radio = app.radio;
        final status = linkStatusOf(radio);
        final node = radio.online ? radio.node : null;
        final battery = node?.batteryPercent;
        final validBattery = battery != null && battery >= 0 && battery <= 100
            ? battery
            : null;
        return SafeArea(
          child: SingleChildScrollView(
            padding: const EdgeInsets.fromLTRB(20, 8, 20, 24),
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  'Состояние связи',
                  style: Theme.of(context).textTheme.headlineSmall,
                ),
                const SizedBox(height: 12),
                StatusChip(label: status.label, tone: status.tone),
                const SizedBox(height: 8),
                Text(
                  status.hint,
                  style: TextStyle(color: colors.onSurfaceVariant),
                ),
                const SizedBox(height: 16),
                _row(
                  'Телефон и рация',
                  radio.online
                      ? 'Wi-Fi · отклик ${radio.rttMs == null ? 'нет данных' : '${radio.rttMs} мс'}'
                      : 'Нет связи',
                ),
                _row(
                  'Заряд рации',
                  validBattery != null
                      ? '$validBattery%${node!.charging ? ' (зарядка)' : ''}'
                      : 'нет данных',
                ),
                _row(
                  'Радиомодуль',
                  node != null && node.pod.isNotEmpty ? node.pod : 'нет данных',
                ),
                _row(
                  'Уровень сигнала',
                  node?.rssi != null
                      ? 'RSSI ${node!.rssi} дБм · SNR ${node.snr == null ? 'нет данных' : '${node.snr} дБ'}'
                      : 'нет данных',
                ),
                _row('Последняя связь', app.peerLastContactLabel),
                _row('В очереди', '${radio.queueCount}'),
              ],
            ),
          ),
        );
      },
    );
  }

  static Widget _row(String label, String value) => Padding(
    padding: const EdgeInsets.symmetric(vertical: 6),
    child: Row(
      mainAxisAlignment: MainAxisAlignment.spaceBetween,
      spacing: 12,
      children: [
        Text(label, style: const TextStyle(fontSize: 14)),
        Flexible(
          child: Text(
            value,
            textAlign: TextAlign.end,
            style: const TextStyle(fontWeight: FontWeight.w600),
          ),
        ),
      ],
    ),
  );
}
