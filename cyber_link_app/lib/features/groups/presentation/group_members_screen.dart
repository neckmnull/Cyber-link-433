import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/avatar_style.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/ui_components.dart';
import 'group_dialogs.dart';
import 'group_style.dart';

/// Shows the active group's members and membership controls (invite, remove,
/// leave). Creator-only actions are hidden for regular members.
class GroupMembersScreen extends StatefulWidget {
  const GroupMembersScreen({super.key});

  @override
  State<GroupMembersScreen> createState() => _GroupMembersScreenState();
}

class _GroupMembersScreenState extends State<GroupMembersScreen> {
  bool _busy = false;

  Future<void> _remove(
    BuildContext context,
    RadioBackend radio,
    GroupMember member,
  ) async {
    final confirmed = await showConfirmation(
      context,
      title: 'Исключить «${member.name}»?',
      message:
          'Участник потеряет доступ к группе, а остальные рации получат '
          'новый ключ.',
      confirmLabel: 'Исключить',
      danger: true,
    );
    if (!confirmed || !context.mounted) return;
    setState(() => _busy = true);
    try {
      final error = await radio.removeFromGroup(member.index);
      if (error != null && context.mounted) showAppSnackBar(context, error);
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  Future<void> _leave(
    BuildContext context,
    RadioBackend radio,
    GroupState group,
  ) async {
    final confirmed = await showConfirmation(
      context,
      title: 'Выйти из группы?',
      message: group.isCreator
          ? 'Группа останется без создателя: никто больше не сможет приглашать '
                'участников и менять ключ. Ключ группы на этой рации будет '
                'удалён.'
          : 'Ключ группы на этой рации будет удалён, а остальные участники '
                'получат новый ключ.',
      confirmLabel: 'Выйти',
      danger: true,
    );
    if (!confirmed || !context.mounted) return;
    setState(() => _busy = true);
    try {
      final error = await radio.leaveGroup();
      if (!context.mounted) return;
      if (error != null) {
        showAppSnackBar(context, error);
      } else {
        Navigator.of(context).popUntil((route) => route.isFirst);
      }
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final group = radio.node?.group;
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(title: const Text('Участники')),
      body: group == null
          ? const EmptyState(
              icon: Icons.group_off_outlined,
              title: 'Группы нет',
              message: 'Вы не состоите в группе.',
            )
          : ListView(
              padding: const EdgeInsets.only(bottom: 24),
              children: [
                SectionHeader(
                  'Группа «${group.name}» · участников: ${group.members.length}',
                ),
                for (final member in group.members) ...[
                  ListTile(
                    leading: Avatar(
                      initials: initialsOf(member.name),
                      style: AvatarStyle(
                        tint: AvatarTint
                            .values[member.index % AvatarTint.values.length],
                      ),
                    ),
                    title: Text(member.name),
                    subtitle: Text(groupMemberSubtitle(group, member)),
                  ),
                  if (group.isCreator &&
                      member.index != 0 &&
                      member.index != group.me)
                    Padding(
                      padding: const EdgeInsets.fromLTRB(72, 0, 16, 4),
                      child: Align(
                        alignment: Alignment.centerLeft,
                        child: TextButton.icon(
                          style: TextButton.styleFrom(
                            foregroundColor: theme.colorScheme.error,
                            minimumSize: const Size(48, 48),
                          ),
                          icon: const Icon(
                            Icons.person_remove_outlined,
                            size: 18,
                          ),
                          label: const Text('Исключить'),
                          onPressed: _busy
                              ? null
                              : () => _remove(context, radio, member),
                        ),
                      ),
                    ),
                ],
                const Divider(),
                if (group.isCreator)
                  Padding(
                    padding: const EdgeInsets.fromLTRB(16, 16, 16, 8),
                    child: FilledButton.icon(
                      style: FilledButton.styleFrom(
                        minimumSize: const Size(double.infinity, 48),
                      ),
                      icon: const Icon(Icons.person_add_outlined),
                      label: const Text('Пригласить'),
                      onPressed: _busy
                          ? null
                          : () => showInviteMemberDialog(context),
                    ),
                  ),
                Padding(
                  padding: const EdgeInsets.fromLTRB(16, 8, 16, 24),
                  child: OutlinedButton.icon(
                    style: OutlinedButton.styleFrom(
                      foregroundColor: theme.colorScheme.error,
                      minimumSize: const Size(double.infinity, 48),
                    ),
                    icon: const Icon(Icons.logout),
                    label: const Text('Выйти из группы'),
                    onPressed: _busy
                        ? null
                        : () => _leave(context, radio, group),
                  ),
                ),
              ],
            ),
    );
  }
}
