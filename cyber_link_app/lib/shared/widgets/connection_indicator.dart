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

/// Link state in the app bar of every main screen. Tapping explains it.
class ConnectionIndicator extends StatelessWidget {
  const ConnectionIndicator({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final status = linkStatusOf(controller.radio);
    final colors = Theme.of(context).colorScheme;
    return IconButton(
      tooltip: status.label,
      iconSize: controller.settings.largeTargets ? 34 : 24,
      icon: Icon(
        switch (status.tone) {
          StatusTone.success => Icons.wifi_tethering,
          StatusTone.danger => Icons.wifi_tethering_off,
          _ => Icons.wifi_tethering_error,
        },
        color: status.tone == StatusTone.danger
            ? colors.error
            : colors.onSurface,
      ),
      onPressed: () => showModalBottomSheet<void>(
        context: context,
        showDragHandle: true,
        builder: (context) => SafeArea(
          child: Padding(
            padding: const EdgeInsets.fromLTRB(20, 8, 20, 24),
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                StatusChip(label: status.label, tone: status.tone),
                const SizedBox(height: 12),
                Text(status.hint),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
