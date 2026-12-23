import 'package:flutter/material.dart';

import '../../app/state/app_controller.dart';
import '../../app/theme/app_theme.dart';
import 'ui_components.dart';

Future<void> askAndStartSos(BuildContext context) async {
  final controller = AppControllerScope.of(context);
  final confirmed = await showConfirmation(
    context,
    title: 'Подать сигнал SOS?',
    message:
        'Это открытый сигнал. Все поблизости с такой рацией смогут прочитать '
        'его без сопряжения, включая координаты, если телефон успеет их определить. '
        'Никто не подтверждает приём. Вызова спасателей нет. '
        'Рация повторяет SOS каждые 30 секунд даже после выхода из приложения.',
    confirmLabel: 'Подать SOS',
    danger: true,
  );
  if (confirmed && context.mounted) await controller.startSos();
}

/// Shown on the main screens and in the chat while the alarm repeats.
class SosBanner extends StatelessWidget {
  const SosBanner({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final active = controller.sosActive;
    final busy = controller.sosBusy;
    final error = controller.sosError;
    if (!active && !busy && error == null) return const SizedBox.shrink();
    final label =
        error ??
        (busy
            ? (active ? 'Останавливаем SOS…' : 'Запускаем SOS…')
            : !controller.radio.online
            ? 'Нет связи. SOS может продолжаться на рации.'
            : 'SOS каждые 30 с · передано ${controller.radio.node!.sosSent} · без подтверждения');
    return Material(
      color: kAlarmColor,
      child: Padding(
        padding: const EdgeInsets.only(left: 16),
        child: Row(
          children: [
            const Icon(Icons.sos, color: Colors.white),
            const SizedBox(width: 12),
            Expanded(
              child: Semantics(
                liveRegion: true,
                child: Text(label, style: const TextStyle(color: Colors.white)),
              ),
            ),
            if (active)
              TextButton(
                onPressed: busy ? null : controller.stopSos,
                style: TextButton.styleFrom(foregroundColor: Colors.white),
                child: const Text('Остановить'),
              )
            else if (error != null)
              IconButton(
                tooltip: 'Скрыть предупреждение',
                onPressed: controller.dismissSosError,
                icon: const Icon(Icons.close, color: Colors.white),
              ),
          ],
        ),
      ),
    );
  }
}
