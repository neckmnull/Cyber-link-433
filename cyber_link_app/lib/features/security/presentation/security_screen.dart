// RadioListTile.groupValue/onChanged remain supported on Flutter 3.x.
// ignore_for_file: deprecated_member_use
import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/storage/app_settings.dart';
import '../../../shared/widgets/ui_components.dart';

class SecurityScreen extends StatelessWidget {
  const SecurityScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final settings = controller.settings;
    return Scaffold(
      appBar: AppBar(title: const Text('Безопасность')),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          const SectionHeader('Автоблокировка приложения'),
          for (final option in AutoLock.values)
            RadioListTile<AutoLock>(
              value: option,
              groupValue: settings.autoLock,
              title: Text(option.label),
              onChanged: (value) =>
                  controller.updateSettings(settings.copyWith(autoLock: value)),
            ),
          const Padding(
            padding: EdgeInsets.symmetric(horizontal: 16),
            child: Text(
              'Блокируется только приложение. Рация остаётся разблокированной до '
              'перезапуска.',
            ),
          ),
          const SectionHeader('Переписка'),
          ListTile(
            leading: const Icon(Icons.history_outlined),
            title: Text('Сообщений: ${radio.messages.length}'),
            subtitle: Text(
              'В очереди: ${radio.queueCount}. Хранится только в памяти и '
              'исчезнет, когда приложение закроется.',
            ),
          ),
          ListTile(
            leading: const Icon(Icons.delete_outline),
            title: const Text('Удалить переписку'),
            subtitle: const Text('Вместе с неотправленными сообщениями'),
            onTap: () async {
              final confirmed = await showConfirmation(
                context,
                title: 'Удалить переписку?',
                message:
                    'Сообщения исчезнут из приложения, неотправленные не '
                    'уйдут. Рация помнит последние 32 сообщения, а с картой '
                    'памяти всю переписку, и покажет её снова, если войти '
                    'заново.',
                confirmLabel: 'Удалить',
                danger: true,
              );
              if (confirmed) radio.clearHistory();
            },
          ),
        ],
      ),
    );
  }
}
