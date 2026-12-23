import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/widgets/ui_components.dart';
import 'profile_avatar.dart';

/// Screen for the current user's own profile.
class OwnProfileScreen extends StatelessWidget {
  const OwnProfileScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final profile = controller.profile;
    final theme = Theme.of(context);
    return Scaffold(
      appBar: AppBar(title: const Text('Мой профиль')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          ProfileAvatar(
            initials: profile.initials,
            imagePath: profile.avatarPath,
          ),
          const SizedBox(height: 12),
          Text(profile.nickname, style: theme.textTheme.headlineMedium),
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
          const SizedBox(height: 16),
          const SizedBox(height: 24),
          FilledButton.tonal(
            onPressed: () => Navigator.of(context).pushNamed('/editOwnProfile'),
            child: const Text('Редактировать профиль'),
          ),
          const SizedBox(height: 8),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: Text(
                'Профиль хранится только в этом телефоне и по радио не '
                'передаётся.',
                style: theme.textTheme.bodyMedium,
              ),
            ),
          ),
        ],
      ),
    );
  }
}
