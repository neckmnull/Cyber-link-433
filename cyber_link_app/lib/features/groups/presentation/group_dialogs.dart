import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/widgets/ui_components.dart';

Future<void> showCreateGroupDialog(BuildContext context) async {
  final me = AppControllerScope.of(context).radio.node?.nick ?? '';
  final result = await showDialog<(String, String)>(
    context: context,
    builder: (_) => _CreateGroupDialog(me),
  );
  if (result == null || !context.mounted) return;
  final error = await AppControllerScope.of(context).radio
      .createGroup(result.$1, result.$2);
  if (error != null && context.mounted) showAppSnackBar(context, error);
}

Future<void> showInviteMemberDialog(BuildContext context) async {
  final radio = AppControllerScope.of(context).radio;
  if (radio.node?.e2ee != true) {
    final openPair = await showDialog<bool>(
      context: context,
      builder: (dialogContext) => AlertDialog(
        scrollable: true,
        title: const Text('Пригласить в группу'),
        content: const Text(
          'Сначала сопрягитесь с этой рацией. Пригласить можно только ту '
          'рацию, с которой сейчас выполнен обмен ключами со сверкой шести цифр.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(dialogContext).pop(false),
            child: const Text('Закрыть'),
          ),
          FilledButton(
            onPressed: () => Navigator.of(dialogContext).pop(true),
            child: const Text('К сопряжению'),
          ),
        ],
      ),
    );
    if (openPair == true && context.mounted) {
      Navigator.of(context).pushNamed('/pair');
    }
    return;
  }

  final name = await showDialog<String>(
    context: context,
    builder: (_) => _InviteMemberDialog(radio.node?.friend?.nick ?? ''),
  );
  if (name == null || !context.mounted) return;
  final error = await radio.inviteToGroup(name);
  if (error != null && context.mounted) showAppSnackBar(context, error);
}

class _CreateGroupDialog extends StatefulWidget {
  const _CreateGroupDialog(this.me);

  final String me;

  @override
  State<_CreateGroupDialog> createState() => _CreateGroupDialogState();
}

class _CreateGroupDialogState extends State<_CreateGroupDialog> {
  final TextEditingController _groupName = TextEditingController();
  late final _myName = TextEditingController(text: widget.me);

  @override
  void dispose() {
    _groupName.dispose();
    _myName.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final groupError = _groupName.text.isEmpty
        ? null
        : validateGroupName(_groupName.text);
    final meError = _myName.text.isEmpty
        ? null
        : validateGroupName(_myName.text);
    final canSubmit =
        validateGroupName(_groupName.text) == null &&
        validateGroupName(_myName.text) == null;

    return AlertDialog(
      scrollable: true,
      title: const Text('Создать группу'),
      content: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const Text(
            'Вы станете создателем группы и сможете приглашать и исключать '
            'участников.',
          ),
          const SizedBox(height: 16),
          TextField(
            controller: _groupName,
            autofocus: true,
            textInputAction: TextInputAction.next,
            onChanged: (_) => setState(() {}),
            decoration: InputDecoration(
              labelText: 'Название группы',
              helperText: 'До 8 русских или 16 латинских букв',
              helperMaxLines: 2,
              errorText: groupError,
              errorMaxLines: 2,
            ),
          ),
          const SizedBox(height: 12),
          TextField(
            controller: _myName,
            textInputAction: TextInputAction.done,
            onChanged: (_) => setState(() {}),
            onSubmitted: (_) {
              if (canSubmit) {
                Navigator.of(context)
                    .pop((_groupName.text.trim(), _myName.text.trim()));
              }
            },
            decoration: InputDecoration(
              labelText: 'Ваше имя',
              helperText: 'Как вас увидят другие участники',
              helperMaxLines: 2,
              errorText: meError,
              errorMaxLines: 2,
            ),
          ),
        ],
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Отмена'),
        ),
        FilledButton(
          onPressed: canSubmit
              ? () =>
                    Navigator.of(context)
                        .pop((_groupName.text.trim(), _myName.text.trim()))
              : null,
          child: const Text('Создать'),
        ),
      ],
    );
  }
}

class _InviteMemberDialog extends StatefulWidget {
  const _InviteMemberDialog(this.name);

  final String name;

  @override
  State<_InviteMemberDialog> createState() => _InviteMemberDialogState();
}

class _InviteMemberDialogState extends State<_InviteMemberDialog> {
  late final _name = TextEditingController(text: widget.name);

  @override
  void dispose() {
    _name.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final error = _name.text.isEmpty ? null : validateGroupName(_name.text);
    final canSubmit = validateGroupName(_name.text) == null;

    return AlertDialog(
      scrollable: true,
      title: const Text('Пригласить в группу'),
      content: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const Text(
            'В группу войдёт рация, с которой сейчас выполнено сопряжение. '
            'Участник должен подтвердить приглашение на своей рации.',
          ),
          const SizedBox(height: 16),
          TextField(
            controller: _name,
            autofocus: true,
            textInputAction: TextInputAction.done,
            onChanged: (_) => setState(() {}),
            onSubmitted: (_) {
              if (canSubmit) Navigator.of(context).pop(_name.text.trim());
            },
            decoration: InputDecoration(
              labelText: 'Имя участника',
              helperText: 'До 8 русских или 16 латинских букв',
              helperMaxLines: 2,
              errorText: error,
              errorMaxLines: 2,
            ),
          ),
        ],
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Отмена'),
        ),
        FilledButton(
          onPressed: canSubmit
              ? () => Navigator.of(context).pop(_name.text.trim())
              : null,
          child: const Text('Пригласить'),
        ),
      ],
    );
  }
}
