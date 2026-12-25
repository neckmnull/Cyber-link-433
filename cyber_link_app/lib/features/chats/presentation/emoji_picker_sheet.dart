import 'package:flutter/material.dart';

import '../../../app/theme/app_theme.dart';

class EmojiPickerSheet extends StatefulWidget {
  const EmojiPickerSheet({super.key, required this.recent});

  final List<String> recent;

  static Future<String?> show(
    BuildContext context, {
    required List<String> recent,
  }) => showModalBottomSheet<String>(
    context: context,
    isScrollControlled: true,
    showDragHandle: true,
    builder: (_) => EmojiPickerSheet(recent: recent),
  );

  @override
  State<EmojiPickerSheet> createState() => _EmojiPickerSheetState();
}

class _EmojiPickerSheetState extends State<EmojiPickerSheet> {
  int _category = 0;

  static const _categories = <(String, IconData, List<String>)>[
    (
      'Смайлы',
      Icons.sentiment_satisfied_alt_outlined,
      <String>[
        '😀',
        '😃',
        '😄',
        '😁',
        '😆',
        '😅',
        '😂',
        '🤣',
        '🥲',
        '😊',
        '😇',
        '🙂',
        '🙃',
        '😉',
        '😍',
        '🥰',
        '😘',
        '😋',
        '😛',
        '🤗',
        '🤔',
        '🤭',
        '😎',
        '🥳',
        '😭',
        '😢',
        '😡',
        '😴',
        '🤩',
        '🥹',
        '😌',
        '🤝',
      ],
    ),
    (
      'Жесты',
      Icons.back_hand_outlined,
      <String>[
        '👋',
        '🤚',
        '🖐️',
        '✋',
        '👌',
        '🤌',
        '🤏',
        '✌️',
        '🤞',
        '🫰',
        '🤟',
        '🤘',
        '🤙',
        '👈',
        '👉',
        '👇',
        '👍',
        '👎',
        '✊',
        '👊',
        '👏',
        '🙌',
        '👐',
        '🤲',
        '🙏',
        '💪',
        '🫶',
        '❤️',
        '💔',
        '💯',
        '✨',
        '🔥',
      ],
    ),
    (
      'Природа',
      Icons.eco_outlined,
      <String>[
        '🐶',
        '🐱',
        '🐭',
        '🐹',
        '🐰',
        '🦊',
        '🐻',
        '🐼',
        '🐨',
        '🐯',
        '🦁',
        '🐸',
        '🐵',
        '🐧',
        '🐦',
        '🦋',
        '🌷',
        '🌹',
        '🌻',
        '🌼',
        '🌈',
        '☀️',
        '🌙',
        '⭐',
        '🌟',
        '☁️',
        '❄️',
        '🍀',
        '🌿',
        '🌊',
        '🌸',
        '🌺',
      ],
    ),
    (
      'Еда',
      Icons.restaurant_outlined,
      <String>[
        '🍏',
        '🍎',
        '🍐',
        '🍊',
        '🍋',
        '🍌',
        '🍉',
        '🍇',
        '🍓',
        '🫐',
        '🍒',
        '🍑',
        '🥭',
        '🍍',
        '🥥',
        '🥝',
        '🍅',
        '🥑',
        '🥕',
        '🌽',
        '🍕',
        '🍔',
        '🍟',
        '🌮',
        '🍜',
        '🍣',
        '🍰',
        '🍩',
        '🍪',
        '🍫',
        '☕',
        '🧋',
      ],
    ),
    (
      'Путешествия',
      Icons.flight_outlined,
      <String>[
        '🚗',
        '🚕',
        '🚌',
        '🚎',
        '🏎️',
        '🚲',
        '🛵',
        '🚆',
        '✈️',
        '🚀',
        '🚁',
        '⛵',
        '🚢',
        '🏖️',
        '🏔️',
        '🌋',
        '🏠',
        '🏰',
        '🗽',
        '🌆',
        '🌃',
        '🌉',
        '🎡',
        '🎢',
        '🗺️',
        '🧭',
        '🎒',
        '🧳',
        '🏕️',
        '🛣️',
        '🌍',
        '🛫',
      ],
    ),
    (
      'Символы',
      Icons.emoji_events_outlined,
      <String>[
        '🎉',
        '🎊',
        '🎁',
        '🎈',
        '🎂',
        '🎵',
        '🎶',
        '🎤',
        '🎧',
        '🎮',
        '🎨',
        '⚽',
        '🏀',
        '🏆',
        '🥇',
        '💎',
        '💡',
        '📱',
        '💻',
        '📷',
        '📚',
        '✉️',
        '🔔',
        '✅',
        '❌',
        '❓',
        '❗',
        '➕',
        '❤️',
        '💛',
        '💚',
        '💙',
      ],
    ),
  ];

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final recent = widget.recent.isEmpty
        ? const <String>['😀', '😂', '😊', '❤️', '👍', '🙏', '✨', '🔥']
        : widget.recent;
    final emojis = _category == 0
        ? <String>{...recent, ..._categories.first.$3}.toList()
        : _categories[_category - 1].$3;

    return SafeArea(
      child: SizedBox(
        height: MediaQuery.sizeOf(context).height * .48,
        child: Column(
          children: [
            Padding(
              padding: const EdgeInsets.fromLTRB(20, 4, 12, 8),
              child: Row(
                children: [
                  Expanded(
                    child: Text(
                      _category == 0
                          ? 'Недавние и популярные'
                          : _categories[_category - 1].$1,
                      style: theme.textTheme.titleLarge,
                    ),
                  ),
                  IconButton(
                    tooltip: 'Закрыть',
                    onPressed: () => Navigator.of(context).pop(),
                    icon: const Icon(Icons.close_rounded),
                  ),
                ],
              ),
            ),
            SizedBox(
              height: 48,
              child: ListView(
                padding: const EdgeInsets.symmetric(horizontal: 12),
                scrollDirection: Axis.horizontal,
                children: [
                  _categoryButton(0, Icons.schedule, 'Недавние'),
                  for (var i = 0; i < _categories.length; i++)
                    _categoryButton(
                      i + 1,
                      _categories[i].$2,
                      _categories[i].$1,
                    ),
                ],
              ),
            ),
            Expanded(
              child: GridView.builder(
                padding: const EdgeInsets.all(12),
                gridDelegate: const SliverGridDelegateWithMaxCrossAxisExtent(
                  maxCrossAxisExtent: 52,
                  mainAxisSpacing: 4,
                  crossAxisSpacing: 4,
                ),
                itemCount: emojis.length,
                itemBuilder: (context, index) {
                  final emoji = emojis[index];
                  return Semantics(
                    button: true,
                    label: 'Эмодзи $emoji',
                    child: InkWell(
                      borderRadius: BorderRadius.circular(M3Shape.small),
                      onTap: () => Navigator.of(context).pop(emoji),
                      child: Center(
                        child: Text(
                          emoji,
                          style: const TextStyle(fontSize: 27),
                        ),
                      ),
                    ),
                  );
                },
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _categoryButton(int index, IconData icon, String label) {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 3),
      child: ChoiceChip(
        avatar: Icon(icon, size: 18),
        label: Text(label),
        selected: _category == index,
        onSelected: (_) => setState(() => _category = index),
      ),
    );
  }
}
