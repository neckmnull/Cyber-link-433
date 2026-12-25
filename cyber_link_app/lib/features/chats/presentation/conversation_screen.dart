import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../core/phone.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/trust.dart';
import '../../contacts/presentation/contacts_screen.dart';
import '../../field/presentation/field_tools.dart';
import '../../field/presentation/map_screen.dart';
import '../../groups/presentation/group_style.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/sos.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../../shared/widgets/wallpaper_background.dart';
import 'emoji_picker_sheet.dart';
import 'wallpaper_screen.dart';
import 'widgets/message_bubble.dart';

/// Keys of conversations in the wallpaper settings.
const String kPeerConversationId = 'peer';
const String kGroupConversationId = 'group';

class ConversationScreenArgs {
  const ConversationScreenArgs({this.group = false});

  final bool group;
}

const List<String> _quickPhrases = <String>[
  'На связи',
  'Принял',
  'Жду на точке',
  'Выдвигаюсь',
  'Нужна помощь',
  'Проверка связи',
];

const Map<int, String> _ttlOptions = <int, String>{
  0: 'Не удалять',
  30: 'Через 30 секунд',
  60: 'Через 1 минуту',
  300: 'Через 5 минут',
  900: 'Через 15 минут',
  3600: 'Через 1 час',
};

class ConversationScreen extends StatefulWidget {
  const ConversationScreen({super.key, this.group = false});

  final bool group;

  @override
  State<ConversationScreen> createState() => _ConversationScreenState();
}

class _ConversationScreenState extends State<ConversationScreen> {
  final TextEditingController _composer = TextEditingController();
  final TextEditingController _searchController = TextEditingController();
  final FocusNode _composerFocus = FocusNode();
  ChatMessage? _replyTo;
  int _ttlSeconds = 0;
  bool _searching = false;
  String _query = '';
  DateTime? _day;
  int? _viewEpoch;
  bool _autoLoadedOlder = false;

  String get _conversationId =>
      widget.group ? kGroupConversationId : kPeerConversationId;

  @override
  void didUpdateWidget(covariant ConversationScreen oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.group != widget.group) _autoLoadedOlder = false;
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    if (_viewEpoch != controller.sessionViewEpoch ||
        radio.session != SessionState.active) {
      _viewEpoch = controller.sessionViewEpoch;
      _searching = false;
      _query = '';
      _day = null;
      _searchController.clear();
      _replyTo = null;
      _autoLoadedOlder = false;
    }
    if (radio.session == SessionState.active &&
        !_autoLoadedOlder &&
        radio.messagesFor(group: widget.group).isEmpty &&
        radio.hasOlder) {
      _autoLoadedOlder = true;
      WidgetsBinding.instance.addPostFrameCallback((_) async {
        if (!mounted) return;
        final error = await radio.loadOlderFor(group: widget.group);
        if (error != null && mounted) showAppSnackBar(context, error);
      });
    }
    final unread = widget.group ? radio.groupUnreadCount : radio.unreadCount;
    if (radio.session != SessionState.active || unread == 0) return;
    // Marking as read notifies listeners, which is not allowed during a build.
    WidgetsBinding.instance.addPostFrameCallback(
      (_) => radio.markRead(group: widget.group),
    );
  }

  @override
  void dispose() {
    _composer.dispose();
    _searchController.dispose();
    _composerFocus.dispose();
    super.dispose();
  }

  Future<void> _chooseDate() async {
    final now = DateTime.now();
    final picked = await showDatePicker(
      context: context,
      initialDate: _day ?? now,
      firstDate: DateTime(2020),
      lastDate: now,
    );
    if (mounted && picked != null) setState(() => _day = picked);
  }

  bool _matchesSearch(ChatMessage m) {
    if (!_searching) return true;
    if (_day != null &&
        (m.old || !DateUtils.isSameDay(m.createdAt.toLocal(), _day))) {
      return false;
    }
    if (_query.isEmpty) return true;
    return '${m.preview}\n${m.text}'.toLowerCase().contains(_query);
  }

  Future<void> _openEmojiPicker() async {
    final controller = AppControllerScope.of(context);
    final emoji = await EmojiPickerSheet.show(
      context,
      recent: controller.settings.recentEmojis,
    );
    if (!mounted || emoji == null) return;

    final current = _composer.value;
    final selection = current.selection;
    final start = selection.isValid
        ? selection.start.clamp(0, current.text.length)
        : current.text.length;
    final end = selection.isValid
        ? selection.end.clamp(start, current.text.length)
        : current.text.length;
    final updatedText = current.text.replaceRange(start, end, emoji);
    _composer.value = TextEditingValue(
      text: updatedText,
      selection: TextSelection.collapsed(offset: start + emoji.length),
    );
    await controller.recordRecentEmoji(emoji);
    if (!mounted) return;
    FocusScope.of(context).requestFocus(_composerFocus);
  }

  bool _confirming = false;

  Future<void> _confirmPhrase(String phrase) async {
    if (_confirming) return;
    _confirming = true;
    try {
      final confirmed = await showConfirmation(
        context,
        title: 'Отправить фразу?',
        message: '«$phrase»',
        confirmLabel: 'Отправить',
      );
      if (mounted && confirmed) _send(phrase);
    } finally {
      _confirming = false;
    }
  }

  void _send(String text) {
    if (text.trim().isEmpty) return;
    final radio = AppControllerScope.of(context).radio;
    radio.send(
      text,
      replyTo: _replyTo,
      ttlSeconds: _ttlSeconds,
      group: widget.group,
    );
    setState(() => _replyTo = null);
  }

  Future<void> _sendLocation() async {
    showAppSnackBar(context, 'Определяем координаты…');
    final error = await AppControllerScope.of(context)
        .sendLocation(group: widget.group);
    if (error != null && mounted) showAppSnackBar(context, error);
  }

  void _showSheet(List<Widget> Function(BuildContext sheet) children) {
    showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (sheet) => SafeArea(
        child: SingleChildScrollView(
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: children(sheet),
          ),
        ),
      ),
    );
  }

  Widget _action(
    BuildContext sheet,
    IconData icon,
    String title,
    VoidCallback onTap, {
    String? subtitle,
  }) => ListTile(
    leading: Icon(icon),
    title: Text(title),
    subtitle: subtitle == null ? null : Text(subtitle),
    onTap: () {
      Navigator.of(sheet).pop();
      onTap();
    },
  );

  void _showMessageMenu(ChatMessage message) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final isStarred = controller.starred(message);
    final statusTitle = message.group
        ? groupStatusDisplay(message).semantics
        : message.status.label;
    _showSheet(
      (sheet) => [
        if (!message.incoming)
          ListTile(
            title: Text(statusTitle),
            subtitle: Text(message.error ?? message.status.explanation),
          ),
        ListTile(
          dense: true,
          title: Text(
            [
              if (message.incoming && message.who != null) 'От: ${message.who}',
              message.incoming ? 'Получено' : 'Создано',
              messageTime(message),
              if (message.status != MessageStatus.queued &&
                  message.error == null)
                'номер в рации ${message.nodeId}',
              '${utf8Length(message.wire)} байт до шифрования',
            ].join(' · '),
          ),
        ),
        _action(
          sheet,
          isStarred ? Icons.star_rounded : Icons.star_outline_rounded,
          isStarred ? 'Убрать из избранного' : 'В избранное',
          () => controller.toggleStar(message),
        ),
        if (!message.incoming && message.status.canRetry)
          _action(
            sheet,
            Icons.refresh,
            'Повторить отправку',
            () => radio.retry(message.id),
          ),
        _action(
          sheet,
          Icons.info_outline,
          'Сведения о передаче',
          () =>
              Navigator.of(context)
                  .pushNamed('/messageDetails', arguments: message.id),
        ),
        if (onAndroid)
          _action(sheet, Icons.volume_up_outlined, 'Прочитать вслух', () async {
            try {
              await speak(message.preview);
            } on PhoneRefused catch (error) {
              if (mounted) showAppSnackBar(context, error.reason);
            }
          }),
        _action(
          sheet,
          Icons.copy_outlined,
          message.geo == null ? 'Копировать' : 'Копировать координаты',
          () => Clipboard.setData(
            ClipboardData(text: message.geo?.coordinates ?? message.text),
          ),
        ),
        _action(
          sheet,
          Icons.reply_outlined,
          'Ответить',
          () => setState(() => _replyTo = message),
        ),
        _action(
          sheet,
          Icons.delete_outline,
          'Удалить из приложения',
          () => controller.deleteMessage(message.id),
          subtitle: message.status == MessageStatus.queued
              ? 'Сообщение не будет отправлено'
              : 'Удаление касается только этого телефона',
        ),
      ],
    );
  }

  void _showAttachMenu() => _showSheet(
    (sheet) => [
      _action(
        sheet,
        Icons.location_on_outlined,
        'Отправить координаты',
        _sendLocation,
      ),
      _action(
        sheet,
        Icons.where_to_vote_outlined,
        'Отметка о состоянии',
        () => composeCheckIn(context, group: widget.group),
        subtitle: 'В норме, в пути, на привале, нужна помощь',
      ),
      _action(
        sheet,
        Icons.medical_services_outlined,
        'Медкарта',
        () => composeMedevac(context, group: widget.group),
        subtitle: 'Срочность, травма, сознание, координаты',
      ),
      _action(
        sheet,
        Icons.poll_outlined,
        'Опрос',
        () => composePoll(context, group: widget.group),
      ),
      _action(
        sheet,
        Icons.draw_outlined,
        'Рисунок',
        () => composeSketch(context, group: widget.group),
      ),
      _action(
        sheet,
        Icons.explore_outlined,
        'Точки и маршрут',
        () => Navigator.of(context).pushNamed('/points'),
        subtitle: 'Метки, направление и расстояние, GPX',
      ),
      _action(sheet, Icons.map_outlined, 'Маршрут с карты', () {
        final controller = AppControllerScope.of(context);
        if (controller.route.isEmpty && controller.marks.isEmpty) {
          Navigator.of(context).pushNamed('/map');
        } else {
          sendMap(context, group: widget.group);
        }
      }, subtitle: 'Нарисовать или отправить метки и путь'),
      if (!AppControllerScope.of(sheet).sosActive &&
          !AppControllerScope.of(sheet).sosBusy)
        _action(
          sheet,
          Icons.sos,
          'Сигнал SOS',
          () => askAndStartSos(context),
          subtitle: 'Повтор каждые 30 секунд',
        ),
    ],
  );

  void _showConversationMenu() => _showSheet(
    (sheet) => [
      _action(
        sheet,
        Icons.star_outline_rounded,
        'Избранное',
        () => Navigator.of(context).pushNamed('/favorites'),
      ),
      if (widget.group) ...[
        if (AppControllerScope.of(sheet).radio.node?.group != null)
          _action(
            sheet,
            Icons.group_outlined,
            'Участники',
            () => Navigator.of(context).pushNamed('/groupMembers'),
          ),
      ] else
        _action(
          sheet,
          Icons.badge_outlined,
          'Имя собеседника',
          () => renamePeer(context),
        ),
      if (onAndroid)
        SwitchListTile(
          secondary: const Icon(Icons.volume_up_outlined),
          title: const Text('Читать входящие вслух'),
          subtitle: const Text('Пока приложение открыто'),
          value: AppControllerScope.of(sheet).autoSpeak,
          onChanged: (on) {
            Navigator.of(sheet).pop();
            _readAloud(on);
          },
        ),
      _action(
        sheet,
        Icons.timer_outlined,
        'Автоудаление сообщений',
        _showTtlMenu,
        subtitle: _ttlOptions[_ttlSeconds],
      ),
      _action(
        sheet,
        Icons.wallpaper_outlined,
        'Фон чата',
        () => Navigator.of(context).pushNamed(
          '/wallpaper',
          arguments: WallpaperScreenArgs(conversationId: _conversationId),
        ),
      ),
      if (!widget.group)
        _action(
          sheet,
          Icons.key_outlined,
          'Сопряжение',
          () => Navigator.of(context).pushNamed('/pair'),
        ),
    ],
  );

  Future<void> _readAloud(bool on) async {
    final controller = AppControllerScope.of(context);
    try {
      if (on) await speak('Буду читать сообщения вслух');
      controller.autoSpeak = on;
    } on PhoneRefused catch (error) {
      if (mounted) showAppSnackBar(context, error.reason);
    }
  }

  void _showTtlMenu() => _showSheet(
    (sheet) => [
      const Padding(
        padding: EdgeInsets.all(16),
        child: Text(
          'Таймер скрывает сообщения в совместимых приложениях. В памяти '
          'раций они сохраняются, пока их не вытеснят следующие, на карту '
          'памяти не пишутся.',
        ),
      ),
      for (final MapEntry(key: seconds, value: label) in _ttlOptions.entries)
        _action(
          sheet,
          seconds == _ttlSeconds
              ? Icons.radio_button_checked
              : Icons.radio_button_off,
          label,
          () => setState(() => _ttlSeconds = seconds),
        ),
    ],
  );

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    if (radio.session != SessionState.active) {
      return const Scaffold();
    }
    final group = radio.node?.group;
    final allMessages = radio.messagesFor(group: widget.group);
    // The parts of a route are shown as one message, by its header.
    final parts = <String>{
      for (final m in allMessages)
        for (final part in controller.routeParts(m)) part.id,
    };
    final messages = [
      for (final m in allMessages)
        if (!parts.contains(m.id) && _matchesSearch(m)) m,
    ];
    final theme = Theme.of(context);
    final titleText = widget.group
        ? (group == null ? 'Группа' : 'Группа ${group.name}')
        : controller.peerName;
    final subtitleText = widget.group
        ? (!radio.online
              ? 'Нет связи с рацией'
              : group == null
              ? 'Вы не в группе'
              : 'Участников: ${group.members.length}')
        : controller.peerLastHeardAt != null
        ? controller.peerLastContactLabel
        : linkStatusOf(radio).label;
    final title = Column(
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          titleText,
          style: theme.textTheme.titleMedium,
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
        ),
        Text(
          subtitleText,
          style: theme.textTheme.labelSmall,
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
        ),
      ],
    );

    return Scaffold(
      appBar: AppBar(
        title: widget.group && group != null
            ? InkWell(
                onTap: () => Navigator.of(context).pushNamed('/groupMembers'),
                child: title,
              )
            : title,
        actions: [
          IconButton(
            tooltip: _searching ? 'Закрыть поиск' : 'Поиск в переписке',
            icon: Icon(_searching ? Icons.close : Icons.search),
            onPressed: () => setState(() {
              _searching = !_searching;
              _day = null;
              _query = '';
              _searchController.clear();
            }),
          ),
          if (widget.group && group != null)
            LargeIconButton(
              icon: Icons.group_outlined,
              tooltip: 'Участники',
              onPressed: () => Navigator.of(context).pushNamed('/groupMembers'),
              largeTargets: controller.settings.largeTargets,
            ),
          LargeIconButton(
            icon: Icons.more_vert,
            tooltip: 'Меню беседы',
            onPressed: _showConversationMenu,
            largeTargets: controller.settings.largeTargets,
          ),
        ],
      ),
      body: Column(
        children: [
          const RadioStatusBar(),
          if (_searching)
            Padding(
              padding: const EdgeInsets.fromLTRB(12, 6, 8, 4),
              child: Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _searchController,
                      autofocus: true,
                      decoration: InputDecoration(
                        hintText: 'Найти сообщение',
                        suffixText: '${messages.length}',
                      ),
                      onChanged: (v) =>
                          setState(() => _query = v.trim().toLowerCase()),
                    ),
                  ),
                  IconButton(
                    tooltip: 'Выбрать дату',
                    icon: const Icon(Icons.calendar_today_outlined),
                    onPressed: _chooseDate,
                  ),
                ],
              ),
            ),
          if (_searching && _day != null)
            Padding(
              padding: const EdgeInsets.fromLTRB(12, 0, 12, 4),
              child: Wrap(
                spacing: 8,
                runSpacing: 4,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  InputChip(
                    label: Text(
                      MaterialLocalizations.of(context).formatMediumDate(_day!),
                    ),
                    onDeleted: () => setState(() => _day = null),
                  ),
                  Text(
                    'Сообщения без времени не попадают',
                    style: theme.textTheme.bodySmall,
                  ),
                ],
              ),
            ),
          if (_searching && messages.isEmpty)
            const Padding(
              padding: EdgeInsets.symmetric(vertical: 8),
              child: Text('Сообщений не найдено'),
            ),
          ConstrainedBox(
            constraints: BoxConstraints(
              maxHeight: MediaQuery.sizeOf(context).height * 0.35,
            ),
            child: SingleChildScrollView(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  const SosBanner(),
                  if (!_searching && radio.holding)
                    MaterialBanner(
                      leading: const Icon(Icons.pause_circle_outline),
                      content: const Text(
                        'Отправка придержана, сообщения ждут в телефоне',
                      ),
                      actions: [
                        TextButton(
                          onPressed: () => radio.holding = false,
                          child: const Text('Отправить'),
                        ),
                      ],
                    ),
                  if (!_searching &&
                      (radio.node?.callsign?.isNotEmpty ?? false))
                    MaterialBanner(
                      leading: Icon(
                        Icons.lock_open,
                        color: theme.colorScheme.tertiary,
                      ),
                      content: const Text(
                        'Открытый текст: сообщения может прочитать любой',
                      ),
                      actions: [
                        TextButton(
                          onPressed: () async {
                            final error = await radio.setCallsign('');
                            if (error != null && context.mounted) {
                              showAppSnackBar(context, error);
                            }
                          },
                          child: const Text('Выключить'),
                        ),
                      ],
                    ),
                  if (!_searching &&
                      !widget.group &&
                      (controller.peerTrust == PeerTrust.unverified ||
                          controller.peerTrust == PeerTrust.changed))
                    MaterialBanner(
                      leading: Icon(
                        Icons.gpp_maybe_outlined,
                        color: theme.colorScheme.tertiary,
                      ),
                      content: Text(
                        controller.peerTrust == PeerTrust.changed
                            ? 'Это не та рация, которую вы проверяли'
                            : 'Собеседник не проверен: код не сверялся здесь',
                      ),
                      actions: [
                        TextButton(
                          onPressed: () =>
                              Navigator.of(context).pushNamed('/contacts'),
                          child: const Text('Подробнее'),
                        ),
                      ],
                    ),
                ],
              ),
            ),
          ),
          if (widget.group && group == null)
            MaterialBanner(
              leading: Icon(
                Icons.group_off_outlined,
                color: theme.colorScheme.tertiary,
              ),
              content: const Text('Вы больше не в группе'),
              actions: [
                TextButton(
                  onPressed: () => Navigator.of(context).pop(),
                  child: const Text('К чатам'),
                ),
              ],
            ),
          Expanded(
            child: WallpaperBackground(
              wallpaper: controller.settings.wallpaperFor(_conversationId),
              child: messages.isEmpty && !_searching && radio.loadingOlder
                  ? const Center(child: CircularProgressIndicator())
                  : ListView.builder(
                      reverse: true,
                      padding: const EdgeInsets.symmetric(vertical: 12),
                      itemCount:
                          messages.length +
                          (!_searching && (radio.hasOlder || radio.loadingOlder)
                              ? 1
                              : 0),
                      itemBuilder: (context, index) {
                        if (index == messages.length) {
                          if (radio.loadingOlder) {
                            return const Padding(
                              padding: EdgeInsets.all(16),
                              child: Center(child: CircularProgressIndicator()),
                            );
                          }
                          return Center(
                            child: TextButton.icon(
                              icon: const Icon(Icons.history),
                              label: const Text('Показать раньше'),
                              onPressed: () async {
                                final error = await radio.loadOlder();
                                if (error != null && context.mounted) {
                                  showAppSnackBar(context, error);
                                }
                              },
                            ),
                          );
                        }
                        final message = messages[messages.length - 1 - index];
                        return MessageBubble(
                          message: message,
                          starred: controller.starred(message),
                          onLongPress: () => _showMessageMenu(message),
                          votes: message.field is Poll
                              ? votesFor(message, allMessages)
                              : null,
                          onVote: message.field is Poll
                              ? (option) => radio.send(
                                  '$kVotePrefix$option',
                                  replyTo: message,
                                  group: widget.group,
                                )
                              : null,
                        );
                      },
                    ),
            ),
          ),
          if (!_searching && _replyTo != null) _replyPreview(theme, _replyTo!),
          if (!_searching)
            SafeArea(
              top: false,
              child: ValueListenableBuilder<TextEditingValue>(
                valueListenable: _composer,
                builder: (context, value, _) {
                  final empty = value.text.trim().isEmpty;
                  final canCompose = !widget.group || group != null;
                  return Column(
                    children: [
                      if (empty && canCompose) _phrases(),
                      _composerRow(canSend: !empty && canCompose),
                    ],
                  );
                },
              ),
            ),
        ],
      ),
    );
  }

  Widget _replyPreview(ThemeData theme, ChatMessage replyTo) => Padding(
    padding: const EdgeInsets.symmetric(horizontal: 16),
    child: Row(
      children: [
        Icon(Icons.reply, size: 18, color: theme.colorScheme.primary),
        const SizedBox(width: 8),
        Expanded(
          child: Text(
            'Ответ: ${replyTo.preview}',
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
          ),
        ),
        IconButton(
          tooltip: 'Отменить ответ',
          icon: const Icon(Icons.close, size: 18),
          onPressed: () => setState(() => _replyTo = null),
        ),
      ],
    ),
  );

  Widget _phrases() => SingleChildScrollView(
    scrollDirection: Axis.horizontal,
    padding: const EdgeInsets.fromLTRB(12, 8, 12, 0),
    child: Row(
      spacing: 8,
      children: [
        for (final phrase in _quickPhrases)
          FilledButton.tonal(
            style: FilledButton.styleFrom(minimumSize: const Size(88, 48)),
            onPressed: () => _confirmPhrase(phrase),
            child: Text(phrase),
          ),
      ],
    ),
  );

  Widget _composerRow({required bool canSend}) {
    final colors = Theme.of(context).colorScheme;
    return Padding(
      padding: const EdgeInsets.fromLTRB(8, 8, 12, 8),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.end,
        children: [
          IconButton.filledTonal(
            tooltip: 'Координаты и полевые инструменты',
            style: IconButton.styleFrom(
              foregroundColor: colors.onSecondaryContainer,
              backgroundColor: colors.secondaryContainer,
              minimumSize: const Size(48, 48),
            ),
            icon: const Icon(Icons.add, size: 24),
            onPressed: _showAttachMenu,
          ),
          const SizedBox(width: 8),
          Expanded(
            child: TextField(
              controller: _composer,
              focusNode: _composerFocus,
              minLines: 1,
              maxLines: 4,
              decoration: InputDecoration(
                hintText: _ttlSeconds == 0
                    ? 'Сообщение'
                    : 'Сообщение с автоудалением',
                prefixIcon: IconButton(
                  tooltip: 'Вставить эмодзи',
                  onPressed: _openEmojiPicker,
                  icon: const Icon(Icons.emoji_emotions_outlined),
                ),
              ),
            ),
          ),
          const SizedBox(width: 8),
          IconButton.filled(
            tooltip: 'Отправить',
            iconSize: 22,
            style: IconButton.styleFrom(
              // Otherwise the colour of the icon theme wins: black on black.
              foregroundColor: colors.onPrimary,
              backgroundColor: colors.primary,
              minimumSize: const Size(48, 48),
              shape: RoundedRectangleBorder(
                borderRadius: BorderRadius.circular(20),
              ),
            ),
            icon: const Icon(Icons.send_rounded),
            onPressed: !canSend
                ? null
                : () {
                    _send(_composer.text);
                    _composer.clear();
                  },
          ),
        ],
      ),
    );
  }
}
