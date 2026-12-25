import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/message.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../contacts/presentation/contacts_screen.dart';
import '../../contacts/presentation/find_screen.dart';
import '../../groups/presentation/group_list_section.dart';
import '../../profiles/presentation/profile_avatar.dart';
import 'conversation_screen.dart';
import 'widgets/chat_card.dart';

/// The firmware talks to one paired radio, so there is one conversation.
class ChatListScreen extends StatelessWidget {
  const ChatListScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    if (radio.session != SessionState.active) {
      return const Scaffold();
    }
    final status = linkStatusOf(radio);
    final last = radio.messages.lastOrNull;
    final name = controller.peerName;
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    final profile = controller.profile;
    final starredCount = controller.starredMessages.length;

    final onTop = controller.settings.groupOnTop && radio.node?.group != null;
    final friend = radio.node?.e2ee != true && last == null
        ? null
        : ChatCard(
            leading: Avatar(
              initials: initialsOf(name),
              style: controller.settings.peerAvatar(),
            ),
            title: name,
            preview: last == null
                ? (radio.hasOlder
                      ? 'Есть более ранние сообщения'
                      : 'Сообщений пока нет')
                : last.incoming
                ? last.preview
                : 'Вы: ${last.preview}',
            footer: [
              if (last != null && !last.incoming)
                StatusChip(
                  label: last.status.label,
                  tone: statusTone(last.status),
                ),
              if (last != null)
                Text(messageTime(last), style: theme.textTheme.labelMedium),
              if (controller.peerTrust == PeerTrust.verified)
                Icon(
                  Icons.verified_user_outlined,
                  size: 16,
                  color: colors.outline,
                ),
            ],
            unread: radio.unreadCount,
            onTap: () => Navigator.of(context).pushNamed('/conversation'),
            onLongPress: () => pinChat(context, group: false),
          );

    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: MainAppBar(
        leading: Padding(
          padding: const EdgeInsets.only(left: 4),
          child: Tooltip(
            message: 'Мой профиль',
            child: InkWell(
              customBorder: const CircleBorder(),
              onTap: () => Navigator.of(context).pushNamed('/ownProfile'),
              child: SizedBox.square(
                dimension: 48,
                child: Center(
                  child: ProfileAvatar(
                    initials: initialsOf(controller.myName),
                    imagePath: profile.avatarPath,
                    style: controller.settings.profileAvatar(),
                    size: 36,
                  ),
                ),
              ),
            ),
          ),
        ),
        title: 'Чаты',
        actions: [
          LargeIconButton(
            tooltip: 'Поиск',
            icon: Icons.search,
            largeTargets: controller.settings.largeTargets,
            onPressed: () => showSearch<void>(
              context: context,
              delegate: _MessageSearch(controller),
            ),
          ),
          IconButton.filledTonal(
            style: IconButton.styleFrom(
              backgroundColor: colors.secondaryContainer,
              foregroundColor: colors.onSecondaryContainer,
            ),
            tooltip: 'Собеседник и ключ',
            icon: const Icon(Icons.contacts_outlined),
            onPressed: () => Navigator.of(context).pushNamed('/contacts'),
          ),
        ],
      ),
      body: ListView(
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 4),
            child: Align(
              alignment: AlignmentDirectional.centerStart,
              child: ActionChip(
                avatar: Icon(
                  starredCount > 0
                      ? Icons.star_rounded
                      : Icons.star_outline_rounded,
                  size: 18,
                ),
                label: Text(
                  starredCount > 0 ? 'Избранное ($starredCount)' : 'Избранное',
                ),
                onPressed: () => Navigator.of(context).pushNamed('/favorites'),
              ),
            ),
          ),
          if (radio.alerts.isNotEmpty)
            Card(
              color: colors.errorContainer,
              child: ExpansionTile(
                textColor: colors.onErrorContainer,
                collapsedTextColor: colors.onErrorContainer,
                iconColor: colors.onErrorContainer,
                collapsedIconColor: colors.onErrorContainer,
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
          if (radio.node?.caller case final caller?) FriendRequestCard(caller),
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
          if (controller.shouldPromptPeerName)
            Card(
              color: colors.secondaryContainer,
              child: Padding(
                padding: const EdgeInsets.all(16),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  spacing: 8,
                  children: [
                    Text(
                      'Подключена новая вторая рация',
                      style: theme.textTheme.titleMedium?.copyWith(
                        color: colors.onSecondaryContainer,
                      ),
                    ),
                    Text(
                      'Имя прежнего собеседника сброшено. Задайте имя для '
                      'новой рации.',
                      style: theme.textTheme.bodyMedium?.copyWith(
                        color: colors.onSecondaryContainer,
                      ),
                    ),
                    Wrap(
                      spacing: 8,
                      runSpacing: 8,
                      children: [
                        FilledButton(
                          style: FilledButton.styleFrom(
                            minimumSize: const Size(48, 48),
                          ),
                          onPressed: () {
                            controller.consumePeerNamePrompt();
                            renamePeer(context, newPeer: true);
                          },
                          child: const Text('Задать имя'),
                        ),
                        OutlinedButton(
                          style: OutlinedButton.styleFrom(
                            minimumSize: const Size(48, 48),
                          ),
                          onPressed: controller.consumePeerNamePrompt,
                          child: const Text('Оставить'),
                        ),
                      ],
                    ),
                  ],
                ),
              ),
            ),
          if (onTop) const GroupListSection(),
          ?friend,
          if (!onTop) const GroupListSection(),
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 12, 16, 96),
            child: Text(
              'Переписка, очередь и метки хранятся в памяти телефона до закрытия приложения или завершения сеанса. Рация хранит не меньше 700 последних сообщений, а с картой памяти всю переписку.',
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

/// Searches the conversation held in memory: text, field messages, statuses, day.
class _MessageSearch extends SearchDelegate<void> {
  _MessageSearch(this.controller)
    : super(searchFieldLabel: 'Текст или номер рации');

  final AppController controller;
  final ValueNotifier<DateTime?> _day = ValueNotifier<DateTime?>(null);

  @override
  void dispose() {
    _day.dispose();
    super.dispose();
  }

  Future<void> _chooseDate(BuildContext context) async {
    final now = DateTime.now();
    final picked = await showDatePicker(
      context: context,
      initialDate: _day.value ?? now,
      firstDate: DateTime(2020),
      lastDate: now,
    );
    if (picked != null && context.mounted) {
      _day.value = picked;
      showSuggestions(context);
    }
  }

  @override
  List<Widget> buildActions(BuildContext context) => [
    IconButton(
      tooltip: 'Выбрать дату',
      icon: const Icon(Icons.calendar_today_outlined),
      onPressed: () => _chooseDate(context),
    ),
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
  Widget buildSuggestions(BuildContext context) =>
      ValueListenableBuilder<DateTime?>(
        valueListenable: _day,
        builder: (context, day, _) => _MessageSearchBody(
          controller: controller,
          queryText: query,
          day: day,
          onClearDay: () => _day.value = null,
          onSessionEnded: () {
            _day.value = null;
            if (query.isNotEmpty) query = '';
          },
          onOpenConversation: (group) {
            close(context, null);
            Navigator.of(context).pushNamed(
              '/conversation',
              arguments: ConversationScreenArgs(group: group),
            );
          },
          onFindRadio: (number) {
            close(context, null);
            Navigator.of(context).pushNamed('/find', arguments: number);
          },
        ),
      );
}

class _MessageSearchBody extends StatefulWidget {
  const _MessageSearchBody({
    required this.controller,
    required this.queryText,
    required this.day,
    required this.onClearDay,
    required this.onSessionEnded,
    required this.onOpenConversation,
    required this.onFindRadio,
  });

  final AppController controller;
  final String queryText;
  final DateTime? day;
  final VoidCallback onClearDay;
  final VoidCallback onSessionEnded;
  final ValueChanged<bool> onOpenConversation;
  final ValueChanged<String> onFindRadio;

  @override
  State<_MessageSearchBody> createState() => _MessageSearchBodyState();
}

class _MessageSearchBodyState extends State<_MessageSearchBody> {
  @override
  void initState() {
    super.initState();
    widget.controller.addListener(_onController);
  }

  @override
  void didUpdateWidget(covariant _MessageSearchBody oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.controller != widget.controller) {
      oldWidget.controller.removeListener(_onController);
      widget.controller.addListener(_onController);
    }
  }

  @override
  void dispose() {
    widget.controller.removeListener(_onController);
    super.dispose();
  }

  void _onController() {
    if (widget.controller.radio.session != SessionState.active) {
      widget.onSessionEnded();
      return;
    }
    if (mounted) setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    if (widget.controller.radio.session != SessionState.active) {
      return const SizedBox.shrink();
    }
    final q = widget.queryText.trim().toLowerCase();
    final day = widget.day;
    final number = widget.controller.radio.node?.nick == null
        ? null
        : radioNumberOf(q);
    final radioTile = number == null
        ? null
        : ListTile(
            leading: const Icon(Icons.person_search_outlined),
            title: Text('Найти рацию ${number.padLeft(4, '0')}'),
            subtitle: const Text('По радио, рядом и через другие рации'),
            trailing: const Icon(Icons.chevron_right),
            onTap: () => widget.onFindRadio(number),
          );
    final dayChip = day == null
        ? null
        : Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                InputChip(
                  label: Text(
                    MaterialLocalizations.of(context).formatMediumDate(day),
                  ),
                  onDeleted: widget.onClearDay,
                ),
                Padding(
                  padding: const EdgeInsets.only(top: 4),
                  child: Text(
                    'Сообщения без времени не попадают',
                    style: Theme.of(context).textTheme.bodySmall,
                  ),
                ),
              ],
            ),
          );
    if (q.isEmpty && day == null) {
      return const Padding(
        padding: EdgeInsets.all(16),
        child: Text(
          'Ищется переписка, которая сейчас в памяти приложения. Введите номер '
          'рации, например 0017, чтобы найти её по радио.',
        ),
      );
    }
    final found = [
      for (final m in widget.controller.radio.allMessages.reversed)
        if ((day == null ||
                (!m.old && DateUtils.isSameDay(m.createdAt.toLocal(), day))) &&
            (q.isEmpty ||
                '${m.who ?? ''} ${m.preview} ${m.text} '
                        '${m.incoming ? '' : m.status.label}'
                    .toLowerCase()
                    .contains(q)))
          m,
    ];
    if (found.isEmpty) {
      return Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          ?dayChip,
          ?radioTile,
          const Padding(
            padding: EdgeInsets.all(16),
            child: Text('Ничего не найдено'),
          ),
        ],
      );
    }
    return ListView(
      children: [
        ?dayChip,
        ?radioTile,
        for (final m in found)
          ListTile(
            leading: Icon(m.incoming ? Icons.call_received : Icons.call_made),
            title: Text(
              m.preview,
              maxLines: 2,
              overflow: TextOverflow.ellipsis,
            ),
            subtitle: Text(
              [
                if (m.group) 'Группа',
                if (m.incoming && m.who != null) m.who!,
                m.incoming ? 'Получено' : m.status.label,
                messageTime(m),
              ].join(' · '),
            ),
            onTap: () => widget.onOpenConversation(m.group),
          ),
      ],
    );
  }
}
