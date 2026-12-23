import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/user_profile.dart';
import '../../../shared/widgets/ui_components.dart';
import 'pick_avatar.dart';
import 'profile_avatar.dart';

/// Screen for editing the current user's local profile.
class EditOwnProfileScreen extends StatelessWidget {
  const EditOwnProfileScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final profile = controller.profile;
    return _EditForm(
      initialNickname: profile.nickname,
      initialUsername: profile.username ?? '',
      initialBio: profile.bio,
      avatarPath: profile.avatarPath,
    );
  }
}

class _EditForm extends StatefulWidget {
  const _EditForm({
    required this.initialNickname,
    required this.initialUsername,
    required this.initialBio,
    required this.avatarPath,
  });

  final String initialNickname;
  final String initialUsername;
  final String initialBio;
  final String? avatarPath;

  @override
  State<_EditForm> createState() => _EditFormState();
}

class _EditFormState extends State<_EditForm> {
  late final TextEditingController _nicknameController;
  late final TextEditingController _usernameController;
  late final TextEditingController _bioController;
  String? _pickedAvatarPath;
  bool _avatarRemoved = false;
  bool _pickingAvatar = false;

  @override
  void initState() {
    super.initState();
    _nicknameController = TextEditingController(text: widget.initialNickname);
    _usernameController = TextEditingController(text: widget.initialUsername);
    _bioController = TextEditingController(text: widget.initialBio);
  }

  @override
  void dispose() {
    _nicknameController.dispose();
    _usernameController.dispose();
    _bioController.dispose();
    super.dispose();
  }

  String get _initials {
    final nickname = _nicknameController.text.trim();
    if (nickname.isEmpty) return widget.initialNickname;
    return nickname
        .split(RegExp(r'\s+'))
        .take(2)
        .map((part) => part.isEmpty ? '?' : part.substring(0, 1))
        .join();
  }

  Future<void> _pickImage() async {
    setState(() => _pickingAvatar = true);
    try {
      final path = await pickAvatar();
      if (!mounted || path == null) return;
      setState(() {
        _pickedAvatarPath = path;
        _avatarRemoved = false;
      });
    } on Exception {
      if (mounted) showAppSnackBar(context, 'Не удалось открыть фотографию.');
    } finally {
      if (mounted) setState(() => _pickingAvatar = false);
    }
  }

  Future<void> _save() async {
    final controller = AppControllerScope.of(context);
    final saved = await controller.updateProfile(
      nickname: _nicknameController.text,
      username: _usernameController.text,
      bio: _bioController.text,
      avatarPath: _pickedAvatarPath,
      clearAvatar: _avatarRemoved,
    );
    if (!mounted) return;
    if (!saved) {
      showAppSnackBar(
        context,
        controller.error?.nextStep ?? 'Сохранение не удалось.',
      );
      return;
    }
    showAppSnackBar(context, 'Профиль обновлён.');
    Navigator.of(context).pop();
  }

  @override
  Widget build(BuildContext context) {
    final effectiveAvatarPath = _avatarRemoved
        ? null
        : _pickedAvatarPath ?? widget.avatarPath;
    return Scaffold(
      appBar: AppBar(title: const Text('Редактировать профиль')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          ProfileAvatar(initials: _initials, imagePath: effectiveAvatarPath),
          const SizedBox(height: 12),
          TextField(
            controller: _nicknameController,
            decoration: const InputDecoration(
              labelText: 'Ник',
              hintText: 'Как вас показывать',
            ),
            maxLength: 40,
          ),
          const SizedBox(height: 12),
          TextField(
            controller: _usernameController,
            decoration: const InputDecoration(
              labelText: 'Имя пользователя',
              hintText: '@username',
            ),
          ),
          const SizedBox(height: 12),
          TextField(
            controller: _bioController,
            decoration: const InputDecoration(
              labelText: 'Биография',
              hintText: 'Не более $kMaxBioLength символов',
            ),
            maxLines: 3,
            maxLength: kMaxBioLength,
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            alignment: WrapAlignment.center,
            children: [
              if (effectiveAvatarPath != null)
                OutlinedButton.icon(
                  onPressed: _pickingAvatar
                      ? null
                      : () => setState(() => _avatarRemoved = true),
                  icon: const Icon(Icons.delete_outline),
                  label: const Text('Удалить аватар'),
                ),
              OutlinedButton.icon(
                onPressed: _pickingAvatar ? null : _pickImage,
                icon: const Icon(Icons.photo_library_outlined),
                label: const Text('Заменить изображение'),
              ),
            ],
          ),
          const SizedBox(height: 24),
          FilledButton(
            onPressed: _pickingAvatar ? null : _save,
            child: const Text('Сохранить'),
          ),
        ],
      ),
    );
  }
}
