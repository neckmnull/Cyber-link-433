import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';

Future<void> renamePeer(BuildContext context) async {
  final controller = AppControllerScope.of(context);
  final name = await showDialog<String>(
    context: context,
    builder: (context) => _RenameDialog(controller.settings.peerName),
  );
  if (name == null || name.trim().isEmpty) return;
  await controller.updateSettings(
    controller.settings.copyWith(peerName: name.trim()),
  );
}

/// Contacts follow the firmware: one paired radio. Trust comes only from the
/// check code confirmed on this phone; nothing is trusted by default.
class ContactsScreen extends StatelessWidget {
  const ContactsScreen({super.key});

  Future<void> _revoke(BuildContext context, AppController controller) async {
    final confirmed = await showConfirmation(
      context,
      title: 'Снять отметку «Проверен»?',
      message:
          'Собеседник будет показан как непроверенный, пока вы снова не сверите '
          'код при сопряжении. Ключи в рации не меняются.',
      confirmLabel: 'Снять отметку',
      danger: true,
    );
    if (confirmed) await controller.setVerifiedKey(null);
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final node = controller.radio.node;
    final trust = controller.peerTrust;
    final theme = Theme.of(context);
    final name = controller.settings.peerName;

    return Scaffold(
      appBar: AppBar(title: const Text('Собеседник и ключ')),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          const SectionHeader('Эта рация'),
          ListTile(
            leading: const Icon(Icons.badge_outlined),
            title: Text(node == null ? 'Нет данных' : 'Рация №${node.node}'),
            subtitle: Text(
              node == null || node.pod.isEmpty
                  ? 'Радиомодуль: нет данных'
                  : 'Радиомодуль: ${node.pod}',
            ),
          ),
          const SectionHeader('Контакты'),
          if (trust == PeerTrust.none)
            ListTile(
              leading: const Icon(Icons.person_add_alt_outlined),
              title: const Text('Контактов нет'),
              subtitle: const Text(
                'Контакт появляется после сопряжения со второй рацией.',
              ),
              trailing: const Icon(Icons.chevron_right),
              onTap: () => Navigator.of(context).pushNamed('/pair'),
            )
          else ...[
            ListTile(
              leading: Avatar(initials: initialsOf(name)),
              title: Text(name),
              subtitle: Text(
                node!.peerKey.isEmpty
                    ? 'Отпечаток ключа неизвестен'
                    : 'Ключ ${node.peerKey}',
              ),
              trailing: StatusChip(
                label: trust.label,
                tone: trust == PeerTrust.verified
                    ? StatusTone.success
                    : StatusTone.warning,
                icon: trust == PeerTrust.verified
                    ? Icons.verified_user_outlined
                    : Icons.gpp_maybe_outlined,
              ),
            ),
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16),
              child: Text(trust.explanation),
            ),
            const SizedBox(height: 8),
            ListTile(
              leading: const Icon(Icons.chat_bubble_outline),
              title: const Text('Открыть переписку'),
              onTap: () => Navigator.of(context).pushNamed('/conversation'),
            ),
            ListTile(
              leading: const Icon(Icons.edit_outlined),
              title: const Text('Изменить имя'),
              onTap: () => renamePeer(context),
            ),
            ListTile(
              leading: const Icon(Icons.pin_outlined),
              title: Text(
                trust == PeerTrust.verified
                    ? 'Сверить код заново'
                    : 'Сверить код проверки',
              ),
              subtitle: const Text(
                'Повторное сопряжение со сверкой шести цифр',
              ),
              onTap: () => Navigator.of(context).pushNamed('/pair'),
            ),
            if (trust == PeerTrust.verified)
              ListTile(
                leading: Icon(
                  Icons.remove_moderator_outlined,
                  color: theme.colorScheme.error,
                ),
                title: const Text('Снять отметку «Проверен»'),
                onTap: () => _revoke(context, controller),
              ),
          ],
        ],
      ),
    );
  }
}

class _RenameDialog extends StatefulWidget {
  const _RenameDialog(this.initial);

  final String initial;

  @override
  State<_RenameDialog> createState() => _RenameDialogState();
}

class _RenameDialogState extends State<_RenameDialog> {
  late final TextEditingController _name = TextEditingController(
    text: widget.initial,
  );

  @override
  void dispose() {
    _name.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => AlertDialog(
    title: const Text('Имя собеседника'),
    content: TextField(
      controller: _name,
      autofocus: true,
      maxLength: 40,
      decoration: const InputDecoration(
        helperText: 'Хранится только в этом телефоне',
      ),
    ),
    actions: [
      TextButton(
        onPressed: () => Navigator.of(context).pop(),
        child: const Text('Отмена'),
      ),
      FilledButton(
        onPressed: () => Navigator.of(context).pop(_name.text),
        child: const Text('Сохранить'),
      ),
    ],
  );
}
