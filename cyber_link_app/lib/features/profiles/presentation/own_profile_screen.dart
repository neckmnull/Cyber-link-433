import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/ui_components.dart';
import 'avatar_style_sheet.dart';
import 'profile_avatar.dart';

/// Screen for the current user's own profile.
class OwnProfileScreen extends StatelessWidget {
  const OwnProfileScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final profile = controller.profile;
    final avatarStyle = controller.settings.profileAvatar();
    final theme = Theme.of(context);
    final node = controller.radio.node;
    final initials = initialsOf(controller.myName);
    final id = Person(node?.number ?? 0, '').id;
    return Scaffold(
      appBar: AppBar(title: const Text('Мой профиль')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          ProfileAvatar(
            initials: initials,
            imagePath: profile.avatarPath,
            style: avatarStyle,
          ),
          const SizedBox(height: 4),
          Center(
            child: TextButton(
              onPressed: () => editAvatarStyle(
                context,
                storageKey: 'profile',
                initials: initials,
                current: avatarStyle,
              ),
              child: const Text('Настроить аватар'),
            ),
          ),
          const SizedBox(height: 8),
          Text(controller.myName, style: theme.textTheme.headlineMedium),
          if (id.isNotEmpty)
            Align(
              alignment: AlignmentDirectional.centerStart,
              child: TextButton.icon(
                onPressed: () async {
                  await Clipboard.setData(ClipboardData(text: id));
                  if (context.mounted) {
                    showAppSnackBar(context, 'Номер скопирован.');
                  }
                },
                icon: const Icon(Icons.copy_outlined, size: 18),
                label: Text('ID $id'),
              ),
            ),
          if (profile.username != null && profile.username!.isNotEmpty) ...[
            const SizedBox(height: 4),
            MonoText('@${profile.username}'),
          ],
          const SizedBox(height: 16),
          const SectionHeader('Биография'),
          Text(
            profile.bio.trim().isEmpty
                ? 'Биография пока не задана.'
                : profile.bio,
          ),
          const SizedBox(height: 24),
          FilledButton.tonal(
            onPressed: () => Navigator.of(context).pushNamed('/editOwnProfile'),
            child: const Text('Редактировать профиль'),
          ),
          const SizedBox(height: 8),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: Text(switch (node?.nick) {
                null =>
                  'Профиль хранится только в этом телефоне и по радио не '
                      'передаётся.',
                '' =>
                  'Ник в рации не задан: собеседник его не видит, и по номеру вас '
                      'не найти. Нажмите «Редактировать профиль».',
                _ =>
                  'Ник видит собеседник и каждый, кто ищет рацию по номеру. Фото и '
                      'биография остаются в этом телефоне.',
              }, style: theme.textTheme.bodyMedium),
            ),
          ),
        ],
      ),
    );
  }
}
