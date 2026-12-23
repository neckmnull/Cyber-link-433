import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../shared/models/message.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/ui_components.dart';

/// The firmware talks to one paired radio, so there is one conversation.
class ChatListScreen extends StatelessWidget {
  const ChatListScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final status = linkStatusOf(radio);
    final last = radio.messages.lastOrNull;
    final name = controller.settings.peerName;

    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: MainAppBar(
        title: 'Чаты',
        actions: [
          IconButton(
            tooltip: 'Поиск по переписке',
            icon: const Icon(Icons.search),
            onPressed: () => showSearch<void>(
              context: context,
              delegate: _MessageSearch(controller),
            ),
          ),
          IconButton(
            tooltip: 'Собеседник и ключ',
            icon: const Icon(Icons.people_outline),
            onPressed: () => Navigator.of(context).pushNamed('/contacts'),
          ),
        ],
      ),
      body: ListView(
        children: [
          if (radio.alerts.isNotEmpty)
            Card(
              color: Theme.of(context).colorScheme.errorContainer,
              child: ExpansionTile(
                leading: const Icon(Icons.sos),
                title: const Text('Открытый SOS · отправитель не проверен'),
                subtitle: Text(
                  'Сигналов: ${radio.alerts.length}. Координаты не проверены.',
                ),
                children: [
                  for (final alert in radio.alerts)
                    ListTile(title: SelectableText(_alertText(alert))),
                ],
              ),
            ),
          if (radio.online && radio.node?.e2ee != true)
            Card(
              child: ListTile(
                leading: const Icon(Icons.key_outlined),
                title: Text(status.label),
                subtitle: Text(status.hint),
                trailing: const Icon(Icons.chevron_right),
                onTap: () => Navigator.of(context).pushNamed('/pair'),
              ),
            ),
          if (controller.peerTrust
              case PeerTrust.unverified || PeerTrust.changed)
            Card(
              child: ListTile(
                leading: const Icon(Icons.gpp_maybe_outlined),
                title: Text(
                  'Собеседник: ${controller.peerTrust.label.toLowerCase()}',
                ),
                subtitle: Text(controller.peerTrust.explanation),
                onTap: () => Navigator.of(context).pushNamed('/contacts'),
              ),
            ),
          if (radio.node?.e2ee == true || last != null)
            ListTile(
              leading: Avatar(initials: initialsOf(name)),
              title: Text(name),
              subtitle: Text(
                last == null
                    ? 'Сообщений пока нет'
                    : last.incoming
                    ? last.preview
                    : '${last.status.label}: ${last.preview}',
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
              ),
              trailing: radio.unreadCount > 0
                  ? Badge(label: Text('${radio.unreadCount}'))
                  : last == null
                  ? null
                  : Text(messageTime(last)),
              onTap: () => Navigator.of(context).pushNamed('/conversation'),
            ),
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 12, 16, 96),
            child: Text(
              'Переписка, очередь и метки хранятся в памяти телефона до закрытия приложения или завершения сеанса. Рация помнит последние 32 сообщения, а с картой памяти всю переписку.',
            ),
          ),
        ],
      ),
    );
  }
}

String _alertText(String wire) {
  final position = parseWire(wire).geo;
  if (position == null) return wire;
  return '$wire\nКоординаты из SOS: ${position.coordinates}';
}

/// Searches the conversation held in memory: text, field messages, statuses.
class _MessageSearch extends SearchDelegate<void> {
  _MessageSearch(this.controller) : super(searchFieldLabel: 'Текст или статус');

  final AppController controller;

  @override
  List<Widget> buildActions(BuildContext context) => [
    if (query.isNotEmpty)
      IconButton(
        tooltip: 'Очистить',
        icon: const Icon(Icons.clear),
        onPressed: () => query = '',
      ),
  ];

  @override
  Widget buildLeading(BuildContext context) =>
      BackButton(onPressed: () => close(context, null));

  @override
  Widget buildResults(BuildContext context) => buildSuggestions(context);

  @override
  Widget buildSuggestions(BuildContext context) {
    final q = query.trim().toLowerCase();
    if (q.isEmpty) {
      return const Padding(
        padding: EdgeInsets.all(16),
        child: Text('Ищется переписка, которая сейчас в памяти приложения.'),
      );
    }
    final found = [
      for (final m in controller.radio.messages.reversed)
        if ('${m.preview} ${m.incoming ? '' : m.status.label}'
            .toLowerCase()
            .contains(q))
          m,
    ];
    if (found.isEmpty) {
      return const Padding(
        padding: EdgeInsets.all(16),
        child: Text('Ничего не найдено'),
      );
    }
    return ListView(
      children: [
        for (final m in found)
          ListTile(
            leading: Icon(m.incoming ? Icons.call_received : Icons.call_made),
            title: Text(
              m.preview,
              maxLines: 2,
              overflow: TextOverflow.ellipsis,
            ),
            subtitle: Text(
              m.incoming
                  ? 'Получено · ${messageTime(m)}'
                  : '${m.status.label} · ${messageTime(m)}',
            ),
            onTap: () {
              close(context, null);
              Navigator.of(context).pushNamed('/conversation');
            },
          ),
      ],
    );
  }
}
