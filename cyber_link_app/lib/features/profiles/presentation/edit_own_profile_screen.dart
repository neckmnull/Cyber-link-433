import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/user_profile.dart';
import '../../../shared/widgets/ui_components.dart';
import 'avatar_style_sheet.dart';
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
      // A radio with nicks takes only what others can type and read.
      initialNickname: controller.radio.node?.nick ?? profile.nickname,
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
    if (nickname.isEmpty) return initialsOf(widget.initialNickname);
    return initialsOf(nickname);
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
    final nick = _nicknameController.text.trim();
    if (controller.radio.node?.nick case final before? when before != nick) {
      final error = validateNick(nick) ?? await controller.radio.setNick(nick);
      if (!mounted) return;
      if (error != null) return showAppSnackBar(context, error);
    }
    final saved = await controller.updateProfile(
      nickname: nick.isEmpty ? controller.profile.nickname : nick,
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
    final controller = AppControllerScope.of(context);
    final avatarStyle = controller.settings.profileAvatar();
    final onAir = controller.radio.node?.nick != null;
    final effectiveAvatarPath = _avatarRemoved
        ? null
        : _pickedAvatarPath ?? widget.avatarPath;
    return Scaffold(
      appBar: AppBar(title: const Text('Редактировать профиль')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          ProfileAvatar(
            initials: _initials,
            imagePath: effectiveAvatarPath,
            style: avatarStyle,
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            alignment: WrapAlignment.center,
            children: [
              TextButton.icon(
                onPressed: _pickingAvatar
                    ? null
                    : () => editAvatarStyle(
                        context,
                        storageKey: 'profile',
                        initials: _initials,
                        current: avatarStyle,
                      ),
                icon: const Icon(Icons.palette_outlined),
                label: const Text('Настроить аватар'),
              ),
              OutlinedButton.icon(
                onPressed: _pickingAvatar ? null : _pickImage,
                icon: const Icon(Icons.photo_library_outlined),
                label: const Text('Заменить изображение'),
              ),
              if (effectiveAvatarPath != null)
                OutlinedButton.icon(
                  onPressed: _pickingAvatar
                      ? null
                      : () => setState(() => _avatarRemoved = true),
                  icon: const Icon(Icons.delete_outline),
                  label: const Text('Удалить аватар'),
                ),
            ],
          ),
          const SizedBox(height: 16),
          TextField(
            controller: _nicknameController,
            onChanged: (_) => setState(() {}),
            maxLength: onAir ? 16 : 40,
            inputFormatters: [
              if (onAir)
                FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9]')),
            ],
            decoration: InputDecoration(
              labelText: 'Ник',
              hintText: onAir ? 'Lev17' : 'Как вас показывать',
              helperText: onAir ? 'До 16 английских букв и цифр' : null,
            ),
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
