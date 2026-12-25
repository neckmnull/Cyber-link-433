import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/demo_node_transport.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/message.dart';

/// Only in the demo: the user plays the second, pretend radio.
Future<void> showDemoStand(BuildContext context, DemoNodeTransport stand) =>
    showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (_) => _DemoStand(stand),
    );

class _DemoStand extends StatefulWidget {
  const _DemoStand(this.stand);

  final DemoNodeTransport stand;

  @override
  State<_DemoStand> createState() => _DemoStandState();
}

class _DemoStandState extends State<_DemoStand> {
  void _do(VoidCallback action) {
    setState(action);
    AppControllerScope.of(context).radio.refresh();
  }

  @override
  Widget build(BuildContext context) {
    final stand = widget.stand;
    return SafeArea(
      child: SingleChildScrollView(
        padding: const EdgeInsets.fromLTRB(16, 0, 16, 24),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          spacing: 8,
          children: [
            Text(
              'Стенд двух раций',
              style: Theme.of(context).textTheme.titleLarge,
            ),
            const Text(
              'Обе рации придуманы, в эфир ничего не уходит. Здесь вы '
              'управляете второй.',
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Вторая рация на связи'),
              subtitle: const Text('Выключите, чтобы сообщения не доходили'),
              value: stand.peerReachable,
              onChanged: (on) => _do(() => stand.peerReachable = on),
            ),
            for (final (icon, title, action) in [
              (
                Icons.chat_outlined,
                'Прислать сообщение',
                () => stand.receive('Вышли к реке, у нас всё хорошо'),
              ),
              (
                Icons.place_outlined,
                'Прислать точку в Красной Поляне',
                () => stand.receive(
                  encodeGeo(const GeoPoint(43.6797, 40.2058, 8)),
                ),
              ),
              (
                Icons.sos,
                'Прислать сигнал SOS',
                () => stand.receiveSos('SOS! Нужна помощь'),
              ),
            ])
              OutlinedButton.icon(
                onPressed: stand.e2ee ? () => _do(action) : null,
                icon: Icon(icon),
                label: Text(title),
              ),
            if (!stand.e2ee)
              const Text('Сообщения появятся после обмена ключами.'),
          ],
        ),
      ),
    );
  }
}
