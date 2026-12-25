import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/widgets/ui_components.dart';
import 'conversation_screen.dart';

class FavoritesScreen extends StatelessWidget {
  const FavoritesScreen({super.key});

  static const String sessionNote =
      'Избранное действует только во время текущего сеанса и очищается при '
      'его завершении: номера сообщений меняются между сеансами, а '
      'тексты сообщений на телефоне не сохраняются.';

  @override
  Widget build(BuildContext context) {
    final app = AppControllerScope.of(context);
    if (app.radio.session != SessionState.active) {
      return const Scaffold();
    }
    final entries = app.starredMessages.reversed.toList();
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    return Scaffold(
      appBar: AppBar(title: const Text('Избранное')),
      body: entries.isEmpty
          ? const EmptyState(
              icon: Icons.star_outline_rounded,
              title: 'Нет избранных сообщений',
              message:
                  'Удерживайте сообщение в беседе и выберите «В избранное».\n\n'
                  '$sessionNote',
            )
          : ListView(
              padding: const EdgeInsets.only(bottom: 24),
              children: [
                Card(
                  color: colors.surfaceContainerLow,
                  child: Padding(
                    padding: const EdgeInsets.all(14),
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      spacing: 10,
                      children: [
                        Icon(
                          Icons.info_outline,
                          size: 20,
                          color: colors.onSurfaceVariant,
                        ),
                        Expanded(
                          child: Text(
                            sessionNote,
                            style: theme.textTheme.bodySmall?.copyWith(
                              color: colors.onSurfaceVariant,
                            ),
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
                for (final m in entries)
                  Padding(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 16,
                      vertical: 4,
                    ),
                    child: Material(
                      color: colors.surfaceContainer,
                      borderRadius: BorderRadius.circular(18),
                      clipBehavior: Clip.antiAlias,
                      child: ListTile(
                        leading: Avatar(
                          initials: initialsOf(
                            m.group
                                ? (m.who ?? 'Группа')
                                : (m.incoming ? app.peerName : 'Вы'),
                          ),
                          style: m.incoming
                              ? app.settings.peerAvatar()
                              : app.settings.profileAvatar(),
                        ),
                        title: Text(
                          m.group
                              ? (m.who ?? 'Группа')
                              : (m.incoming ? app.peerName : 'Вы'),
                          style: theme.textTheme.titleSmall?.copyWith(
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                        subtitle: Text(
                          '${m.preview}\n${messageTime(m)}',
                          maxLines: 3,
                          overflow: TextOverflow.ellipsis,
                        ),
                        isThreeLine: true,
                        onTap: () => Navigator.pushNamed(
                          context,
                          '/conversation',
                          arguments: ConversationScreenArgs(group: m.group),
                        ),
                        trailing: IconButton(
                          tooltip: 'Убрать из избранного',
                          icon: const Icon(Icons.star_rounded),
                          onPressed: () => app.toggleStar(m),
                        ),
                      ),
                    ),
                  ),
              ],
            ),
    );
  }
}
