import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../chats/presentation/conversation_screen.dart';
import '../../chats/presentation/widgets/chat_card.dart';
import 'group_dialogs.dart';
import 'group_style.dart';

/// Asks to put the friend or the group to the top of the list.
Future<void> pinChat(BuildContext context, {required bool group}) async {
  final controller = AppControllerScope.of(context);
  if (controller.radio.node?.group == null) return; // nothing to choose from
  final pinned = controller.settings.groupOnTop == group;
  final confirmed = await showModalBottomSheet<bool>(
    context: context,
    showDragHandle: true,
    builder: (sheet) => SafeArea(
      child: ListTile(
        leading: const Icon(Icons.push_pin_outlined),
        title: Text(pinned ? 'Чат уже наверху' : 'Закрепить чат наверху'),
        onTap: () => Navigator.of(sheet).pop(!pinned),
      ),
    ),
  );
  if (confirmed == true) {
    await controller.updateSettings(
      controller.settings.copyWith(groupOnTop: group),
    );
  }
}

/// Group invitation card, active group chat row, or "create group" entry for
/// [ChatListScreen]. Renders nothing on firmware without group support.
class GroupListSection extends StatefulWidget {
  const GroupListSection({super.key});

  @override
  State<GroupListSection> createState() => _GroupListSectionState();
}

class _GroupListSectionState extends State<GroupListSection> {
  bool _answering = false;

  Future<void> _answerInvite({required bool accept}) async {
    if (_answering) return;
    setState(() => _answering = true);
    try {
      final error = await AppControllerScope.of(context).radio
          .answerInvite(accept: accept);
      if (error != null && mounted) showAppSnackBar(context, error);
    } finally {
      if (mounted) setState(() => _answering = false);
    }
  }

  String _preview(GroupState group, ChatMessage? last) {
    if (last == null) return 'Участников: ${group.members.length}';
    if (last.incoming) {
      return last.who != null ? '${last.who}: ${last.preview}' : last.preview;
    }
    return 'Вы: ${last.preview}';
  }

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final node = radio.node;
    if (node == null || !node.groupSupported) return const SizedBox.shrink();

    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    final group = node.group;
    final invite = node.invite;
    final last = radio.groupMessages.lastOrNull;

    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        if (invite != null)
          Card(
            color: colors.secondaryContainer,
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Row(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Icon(
                        Icons.group_add_outlined,
                        color: colors.onSecondaryContainer,
                      ),
                      const SizedBox(width: 12),
                      Expanded(
                        child: Text(
                          'Вас зовут в группу «$invite»',
                          style: theme.textTheme.titleMedium?.copyWith(
                            color: colors.onSecondaryContainer,
                          ),
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 8),
                  Text(
                    'После вступления откроется общий зашифрованный чат.',
                    style: theme.textTheme.bodyMedium?.copyWith(
                      color: colors.onSecondaryContainer,
                    ),
                  ),
                  const SizedBox(height: 12),
                  Wrap(
                    spacing: 8,
                    runSpacing: 8,
                    children: [
                      FilledButton(
                        style: FilledButton.styleFrom(
                          minimumSize: const Size(48, 48),
                        ),
                        onPressed: _answering
                            ? null
                            : () => _answerInvite(accept: true),
                        child: const Text('Вступить'),
                      ),
                      OutlinedButton(
                        style: OutlinedButton.styleFrom(
                          minimumSize: const Size(48, 48),
                        ),
                        onPressed: _answering
                            ? null
                            : () => _answerInvite(accept: false),
                        child: const Text('Отказаться'),
                      ),
                    ],
                  ),
                ],
              ),
            ),
          ),
        if (group != null)
          ChatCard(
            leading: Avatar(initials: initialsOf(group.name), group: true),
            title: 'Группа ${group.name}',
            preview: _preview(group, last),
            footer: [
              if (last != null && !last.incoming)
                StatusChip(
                  label: groupStatusDisplay(last).label,
                  tone: statusTone(last.status),
                ),
              if (last != null)
                Text(messageTime(last), style: theme.textTheme.labelMedium),
            ],
            unread: radio.groupUnreadCount,
            onTap: () => Navigator.of(context).pushNamed(
              '/conversation',
              arguments: const ConversationScreenArgs(group: true),
            ),
            onLongPress: () => pinChat(context, group: true),
          )
        else
          ChatCard(
            leading: const Avatar(initials: '', icon: Icons.group_add_outlined),
            title: 'Создать группу',
            preview: 'До 8 раций с общим ключом',
            onTap: () => showCreateGroupDialog(context),
          ),
      ],
    );
  }
}
