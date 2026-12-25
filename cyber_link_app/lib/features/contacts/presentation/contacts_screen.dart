import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../core/storage/app_settings.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../profiles/presentation/avatar_style_sheet.dart';

Future<void> renamePeer(BuildContext context, {bool newPeer = false}) async {
  final controller = AppControllerScope.of(context);
  final name = await showDialog<String>(
    context: context,
    builder: (context) => _RenameDialog(controller.peerName, newPeer: newPeer),
  );
  if (name == null) return;
  // Without an own name for the friend his nick is shown.
  await controller.updateSettings(
    controller.settings.copyWith(
      peerName: name.trim().isEmpty ? AppSettings.nobody : name.trim(),
    ),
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
    if (controller.radio.session != SessionState.active) {
      return const Scaffold();
    }
    final node = controller.radio.node;
    final trust = controller.peerTrust;
    final theme = Theme.of(context);
    final name = controller.peerName;
    final peerAvatar = controller.settings.peerAvatar();

    return Scaffold(
      appBar: AppBar(title: const Text('Собеседник и ключ')),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          SettingsGroup(
            title: 'Эта рация',
            rows: [
              SettingsTile(
                icon: Icons.badge_outlined,
                title: node == null ? 'Нет данных' : 'Рация ${node.name}',
                subtitle: node == null || node.pod.isEmpty
                    ? 'Радиомодуль: нет данных'
                    : 'Радиомодуль: ${node.pod}',
                trailing: const SizedBox.shrink(),
              ),
              if (node?.nick != null)
                SettingsTile(
                  icon: Icons.person_search_outlined,
                  title: 'Найти рацию по номеру',
                  subtitle: 'По радио, рядом и через другие рации',
                  onTap: () => Navigator.of(context).pushNamed('/find'),
                ),
            ],
          ),
          const SizedBox(height: 8),
          if (trust == PeerTrust.none)
            SettingsGroup(
              title: 'Контакты',
              rows: [
                SettingsTile(
                  icon: Icons.person_add_alt_outlined,
                  title: 'Контактов нет',
                  subtitle:
                      'Контакт появляется после сопряжения со второй рацией.',
                  onTap: () => Navigator.of(context).pushNamed('/pair'),
                ),
              ],
            )
          else ...[
            const SectionHeader('Контакты'),
            Card(
              child: Padding(
                padding: const EdgeInsets.all(16),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  spacing: 12,
                  children: [
                    Row(
                      spacing: 12,
                      children: [
                        Avatar(
                          initials: initialsOf(name),
                          style: peerAvatar,
                          size: 56,
                        ),
                        Expanded(
                          child: Column(
                            crossAxisAlignment: CrossAxisAlignment.start,
                            spacing: 4,
                            children: [
                              Text(name, style: theme.textTheme.titleLarge),
                              if (node?.friend case final friend?
                                  when friend.id.isNotEmpty ||
                                      friend.nick.isNotEmpty &&
                                          friend.nick != name)
                                Text(
                                  [
                                    if (friend.nick.isNotEmpty &&
                                        friend.nick != name)
                                      'ник ${friend.nick}',
                                    if (friend.id.isNotEmpty) 'ID ${friend.id}',
                                  ].join(' · '),
                                ),
                              Text(
                                node!.peerKey.isEmpty
                                    ? 'Отпечаток ключа неизвестен'
                                    : 'Ключ ${node.peerKey}',
                                style: theme.textTheme.bodyMedium?.copyWith(
                                  color: theme.colorScheme.onSurfaceVariant,
                                ),
                              ),
                              Text(
                                'Последняя связь: ${controller.peerLastContactLabel}',
                                style: theme.textTheme.bodySmall?.copyWith(
                                  color: theme.colorScheme.onSurfaceVariant,
                                ),
                              ),
                            ],
                          ),
                        ),
                      ],
                    ),
                    Wrap(
                      spacing: 8,
                      runSpacing: 8,
                      crossAxisAlignment: WrapCrossAlignment.center,
                      children: [
                        StatusChip(
                          label: trust.label,
                          tone: trust == PeerTrust.verified
                              ? StatusTone.success
                              : StatusTone.warning,
                          icon: trust == PeerTrust.verified
                              ? Icons.verified_user_outlined
                              : Icons.gpp_maybe_outlined,
                        ),
                        TextButton(
                          onPressed: () => editAvatarStyle(
                            context,
                            storageKey: 'contact:peer',
                            initials: initialsOf(name),
                            current: peerAvatar,
                          ),
                          child: const Text('Настроить аватар'),
                        ),
                      ],
                    ),
                    Text(trust.explanation),
                  ],
                ),
              ),
            ),
            const SizedBox(height: 8),
            SettingsGroup(
              rows: [
                SettingsTile(
                  icon: Icons.chat_bubble_outline,
                  title: 'Открыть переписку',
                  onTap: () => Navigator.of(context).pushNamed('/conversation'),
                ),
                SettingsTile(
                  icon: Icons.edit_outlined,
                  title: 'Изменить имя',
                  onTap: () => renamePeer(context),
                ),
                SettingsTile(
                  icon: Icons.pin_outlined,
                  title: trust == PeerTrust.verified
                      ? 'Сверить код заново'
                      : 'Сверить код проверки',
                  subtitle: 'Повторное сопряжение со сверкой шести цифр',
                  onTap: () => Navigator.of(context).pushNamed('/pair'),
                ),
                if (trust == PeerTrust.verified)
                  ListTile(
                    minTileHeight: 60,
                    contentPadding: const EdgeInsets.symmetric(
                      horizontal: 16,
                      vertical: 6,
                    ),
                    leading: CircleAvatar(
                      backgroundColor: theme.colorScheme.errorContainer,
                      foregroundColor: theme.colorScheme.onErrorContainer,
                      child: const Icon(
                        Icons.remove_moderator_outlined,
                        size: 22,
                      ),
                    ),
                    title: const Text('Снять отметку «Проверен»'),
                    trailing: const Icon(Icons.chevron_right),
                    onTap: () => _revoke(context, controller),
                  ),
              ],
            ),
          ],
        ],
      ),
    );
  }
}

class _RenameDialog extends StatefulWidget {
  const _RenameDialog(this.initial, {this.newPeer = false});

  final String initial;
  final bool newPeer;

  @override
  State<_RenameDialog> createState() => _RenameDialogState();
}

class _RenameDialogState extends State<_RenameDialog> {
  late final TextEditingController _name = TextEditingController(
    text: widget.newPeer ? '' : widget.initial,
  );

  @override
  void dispose() {
    _name.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => AlertDialog(
    scrollable: true,
    title: Text(widget.newPeer ? 'Имя нового собеседника' : 'Имя собеседника'),
    content: TextField(
      controller: _name,
      autofocus: true,
      maxLength: 40,
      decoration: InputDecoration(
        hintText: widget.newPeer ? 'Собеседник' : null,
        helperText: widget.newPeer
            ? 'Сверен ключ новой рации. Имя хранится только в этом телефоне.'
            : 'Хранится только в этом телефоне',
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
