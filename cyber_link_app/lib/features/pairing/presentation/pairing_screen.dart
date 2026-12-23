import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/ui_components.dart';

/// Key exchange with the second radio. The step shown follows the radio's state,
/// so it is right even when the second radio started the exchange.
class PairingScreen extends StatelessWidget {
  const PairingScreen({super.key});

  Future<void> _run(BuildContext context, Future<String?> command) async {
    final error = await command;
    if (error != null && context.mounted) showAppSnackBar(context, error);
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final node = radio.node;
    return Scaffold(
      appBar: AppBar(title: const Text('Сопряжение')),
      body: ListView(
        padding: const EdgeInsets.all(20),
        children: switch ((radio.online, node?.pair)) {
          (true, PairStep.compare) => _compare(context, radio, node!.sas),
          (true, PairStep.waitCommit || PairStep.waitReveal) => _waiting(
            context,
            radio,
            'Поиск второй рации. Запустите сопряжение и на ней. Поиск длится '
            '2 минуты.',
          ),
          (true, PairStep.awaitingPeer) => _waiting(
            context,
            radio,
            'Подтвердите код на второй рации.',
          ),
          (true, final step?) => _start(
            context,
            radio,
            step == PairStep.intercepted
                ? 'Обмен ключами не сошёлся. Возможно, его подменили или '
                      'сопряжение перезапустили только на одной рации. '
                      'Запустите его заново на обеих.'
                : switch (controller.peerTrust) {
                    PeerTrust.none =>
                      'Рации обменяются ключами шифрования. Запустите '
                          'сопряжение на обеих.',
                    PeerTrust.verified =>
                      'Сопряжение выполнено, собеседник проверен. Повторяйте '
                          'его, только если вторую рацию заменили или '
                          'перезапустили.',
                    _ => controller.peerTrust.explanation,
                  },
          ),
          _ => const [
            Text('Нет связи с рацией. Подключитесь к её сети Wi-Fi.'),
          ],
        },
      ),
    );
  }

  List<Widget> _start(BuildContext context, RadioBackend radio, String text) =>
      [
        Text(text),
        const SizedBox(height: 20),
        FilledButton(
          onPressed: () => _run(context, radio.startPairing(nearby: true)),
          child: const Text('Рации рядом: по Wi-Fi 2,4 ГГц'),
        ),
        const SizedBox(height: 8),
        OutlinedButton(
          onPressed: () => _run(context, radio.startPairing(nearby: false)),
          child: const Text('На расстоянии: по радио 433 МГц'),
        ),
      ];

  List<Widget> _waiting(
    BuildContext context,
    RadioBackend radio,
    String text,
  ) => [
    const Center(child: CircularProgressIndicator()),
    const SizedBox(height: 20),
    Text(text, textAlign: TextAlign.center),
    const SizedBox(height: 20),
    OutlinedButton(
      onPressed: () => _run(context, radio.cancelPairing()),
      child: const Text('Отмена'),
    ),
  ];

  List<Widget> _compare(BuildContext context, RadioBackend radio, String sas) =>
      [
        const Text(
          'Сверьте код проверки с экраном второй рации. Если коды различаются, '
          'обмен ключами мог быть перехвачен: отклоните сопряжение.',
        ),
        const SizedBox(height: 24),
        Text(
          sas,
          textAlign: TextAlign.center,
          semanticsLabel: sas.split('').join(' '),
          style: Theme.of(context).textTheme.displayMedium,
        ),
        const SizedBox(height: 24),
        FilledButton(
          onPressed: () => _run(context, radio.answerSas(matches: true)),
          child: const Text('Коды совпадают'),
        ),
        const SizedBox(height: 8),
        OutlinedButton(
          onPressed: () => _run(context, radio.answerSas(matches: false)),
          child: const Text('Отклонить'),
        ),
      ];
}
