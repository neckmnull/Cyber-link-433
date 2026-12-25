import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../contacts/presentation/contacts_screen.dart';

/// Key exchange with the second radio. The step shown follows the radio's state,
/// so it is right even when the second radio started the exchange.
class PairingScreen extends StatefulWidget {
  const PairingScreen({super.key});

  @override
  State<PairingScreen> createState() => _PairingScreenState();
}

class _PairingScreenState extends State<PairingScreen> {
  bool _promptScheduled = false;

  Future<void> _run(BuildContext context, Future<String?> command) async {
    final error = await command;
    if (error != null && context.mounted) showAppSnackBar(context, error);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final controller = AppControllerScope.of(context);
    // A radio that knows nicks tells its own in a second or two.
    if (controller.shouldPromptPeerName &&
        controller.radio.node?.nick == null &&
        !_promptScheduled) {
      _promptScheduled = true;
      WidgetsBinding.instance.addPostFrameCallback((_) async {
        _promptScheduled = false;
        if (!mounted || !controller.consumePeerNamePrompt()) return;
        await renamePeer(context, newPeer: true);
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final node = radio.node;
    final hasPair = node != null && (node.e2ee || node.peerKey.isNotEmpty);
    return Scaffold(
      appBar: AppBar(title: const Text('Сопряжение')),
      body: ListView(
        padding: const EdgeInsets.all(20),
        children: switch ((radio.online, node?.pair)) {
          (true, PairStep.compare) => _compare(context, radio, node!.sas),
          (true, PairStep.waitCommit || PairStep.waitReveal) => _waiting(
            context,
            radio,
            'Поиск второй рации. На ней нужно запустить сопряжение или принять '
            'ваш запрос. Поиск длится 2 минуты.',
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
            hasPair: hasPair,
          ),
          _ => const [
            Text('Нет связи с рацией. Подключитесь к её сети Wi-Fi.'),
          ],
        },
      ),
    );
  }

  List<Widget> _start(
    BuildContext context,
    RadioBackend radio,
    String text, {
    required bool hasPair,
  }) => [
    Text(text),
    if (hasPair) ...[
      const SizedBox(height: 12),
      Card(
        child: Padding(
          padding: const EdgeInsets.all(14),
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            spacing: 10,
            children: const [
              Icon(Icons.info_outline),
              Expanded(
                child: Text(
                  'Личный чат перейдёт к новой рации. Чтобы писать прежней, '
                  'сопрягитесь с ней снова. В группе остаются все.',
                ),
              ),
            ],
          ),
        ),
      ),
    ],
    const SizedBox(height: 20),
    FilledButton(
      style: FilledButton.styleFrom(minimumSize: const Size(48, 48)),
      onPressed: () => _run(context, radio.startPairing(nearby: true)),
      child: const Text('Рации рядом: по Wi-Fi 2,4 ГГц'),
    ),
    const SizedBox(height: 8),
    OutlinedButton(
      style: OutlinedButton.styleFrom(minimumSize: const Size(48, 48)),
      onPressed: () => _run(context, radio.startPairing(nearby: false)),
      child: const Text('На расстоянии: по радио 433 МГц'),
    ),
    if (radio.node?.nick != null) ...[
      const SizedBox(height: 8),
      OutlinedButton(
        style: OutlinedButton.styleFrom(minimumSize: const Size(48, 48)),
        onPressed: () => Navigator.of(context).pushNamed('/find'),
        child: const Text('Найти рацию по номеру'),
      ),
    ],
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
      style: OutlinedButton.styleFrom(minimumSize: const Size(48, 48)),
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
          style: FilledButton.styleFrom(minimumSize: const Size(48, 48)),
          onPressed: () => _run(context, radio.answerSas(matches: true)),
          child: const Text('Коды совпадают'),
        ),
        const SizedBox(height: 8),
        OutlinedButton(
          style: OutlinedButton.styleFrom(minimumSize: const Size(48, 48)),
          onPressed: () => _run(context, radio.answerSas(matches: false)),
          child: const Text('Отклонить'),
        ),
      ];
}
