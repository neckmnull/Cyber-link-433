import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/trust.dart';
import '../../contacts/presentation/contacts_screen.dart';
import '../../field/presentation/field_tools.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/sos.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../../shared/widgets/wallpaper_background.dart';
import 'emoji_picker_sheet.dart';
import 'wallpaper_screen.dart';
import 'widgets/message_bubble.dart';

/// Key of the only conversation in the wallpaper settings.
const String kPeerConversationId = 'peer';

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
  60: 'Через 1 минуту',
  900: 'Через 15 минут',
  3600: 'Через 1 час',
};

class ConversationScreen extends StatefulWidget {
  const ConversationScreen({super.key});

  @override
  State<ConversationScreen> createState() => _ConversationScreenState();
}

class _ConversationScreenState extends State<ConversationScreen> {
  final TextEditingController _composer = TextEditingController();
  final FocusNode _composerFocus = FocusNode();
  ChatMessage? _replyTo;
  int _ttlSeconds = 0;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final radio = AppControllerScope.of(context).radio;
    if (radio.unreadCount == 0) return;
    // Marking as read notifies listeners, which is not allowed during a build.
    WidgetsBinding.instance.addPostFrameCallback((_) => radio.markRead());
  }

  @override
  void dispose() {
    _composer.dispose();
    _composerFocus.dispose();
    super.dispose();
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
    radio.send(text, replyTo: _replyTo, ttlSeconds: _ttlSeconds);
    setState(() => _replyTo = null);
  }

  Future<void> _sendLocation() async {
    showAppSnackBar(context, 'Определяем координаты…');
    final error = await AppControllerScope.of(context).sendLocation();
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
    final radio = AppControllerScope.of(context).radio;
    _showSheet(
      (sheet) => [
        if (!message.incoming)
          ListTile(
            title: Text(message.status.label),
            subtitle: Text(message.error ?? message.status.explanation),
          ),
        ListTile(
          dense: true,
          title: Text(
            [
              message.incoming ? 'Получено' : 'Создано',
              messageTime(message),
              if (message.nodeId > 0) 'номер в рации ${message.nodeId}',
              '${utf8Length(message.wire)} байт до шифрования',
            ].join(' · '),
          ),
        ),
        if (message.status == MessageStatus.failed)
          _action(
            sheet,
            Icons.refresh,
            'Повторить отправку',
            () => radio.retry(message.id),
          ),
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
          () => radio.delete(message.id),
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
        () => composeCheckIn(context),
        subtitle: 'В норме, в пути, на привале, нужна помощь',
      ),
      _action(
        sheet,
        Icons.medical_services_outlined,
        'Медкарта',
        () => composeMedevac(context),
        subtitle: 'Срочность, травма, сознание, координаты',
      ),
      _action(sheet, Icons.poll_outlined, 'Опрос', () => composePoll(context)),
      _action(
        sheet,
        Icons.draw_outlined,
        'Рисунок',
        () => composeSketch(context),
      ),
      _action(
        sheet,
        Icons.explore_outlined,
        'Точки и маршрут',
        () => Navigator.of(context).pushNamed('/points'),
        subtitle: 'Метки, направление и расстояние, GPX',
      ),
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
        Icons.badge_outlined,
        'Имя собеседника',
        () => renamePeer(context),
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
          arguments: const WallpaperScreenArgs(
            conversationId: kPeerConversationId,
          ),
        ),
      ),
      _action(
        sheet,
        Icons.key_outlined,
        'Сопряжение',
        () => Navigator.of(context).pushNamed('/pair'),
      ),
    ],
  );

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
    final messages = radio.messages;
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(
        title: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              controller.settings.peerName,
              style: theme.textTheme.titleLarge,
              overflow: TextOverflow.ellipsis,
            ),
            Text(linkStatusOf(radio).label, style: theme.textTheme.labelMedium),
          ],
        ),
        actions: [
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
          const SosBanner(),
          if (radio.node?.callsign case final callsign?
              when callsign.isNotEmpty)
            MaterialBanner(
              leading: Icon(Icons.lock_open, color: theme.colorScheme.tertiary),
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
          if (controller.peerTrust
              case PeerTrust.unverified || PeerTrust.changed)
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
                  onPressed: () => Navigator.of(context).pushNamed('/contacts'),
                  child: const Text('Подробнее'),
                ),
              ],
            ),
          Expanded(
            child: WallpaperBackground(
              wallpaper: controller.settings.wallpaperFor(kPeerConversationId),
              child: ListView.builder(
                reverse: true,
                padding: const EdgeInsets.symmetric(vertical: 12),
                itemCount: messages.length + (radio.hasOlder ? 1 : 0),
                itemBuilder: (context, index) {
                  if (index == messages.length) {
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
                    onLongPress: () => _showMessageMenu(message),
                    votes: message.field is Poll
                        ? votesFor(message, messages)
                        : null,
                    onVote: message.field is Poll
                        ? (option) => radio.send(
                            '$kVotePrefix$option',
                            replyTo: message,
                          )
                        : null,
                  );
                },
              ),
            ),
          ),
          if (_replyTo case final replyTo?) _replyPreview(theme, replyTo),
          SafeArea(
            top: false,
            child: ValueListenableBuilder<TextEditingValue>(
              valueListenable: _composer,
              builder: (context, value, _) {
                final empty = value.text.trim().isEmpty;
                return Column(
                  children: [
                    if (empty) _phrases(),
                    _composerRow(canSend: !empty),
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

  Widget _composerRow({required bool canSend}) => Padding(
    padding: const EdgeInsets.fromLTRB(4, 8, 12, 8),
    child: Row(
      crossAxisAlignment: CrossAxisAlignment.end,
      children: [
        IconButton(
          tooltip: 'Координаты и полевые инструменты',
          icon: const Icon(Icons.add_circle_outline),
          onPressed: _showAttachMenu,
        ),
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
            foregroundColor: Theme.of(context).colorScheme.onPrimary,
            minimumSize: const Size(48, 48),
            shape: const CircleBorder(),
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
