import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/avatar_style.dart';
import '../../../shared/widgets/ui_components.dart';

Future<void> editAvatarStyle(
  BuildContext context, {
  required String storageKey,
  required String initials,
  bool group = false,
  required AvatarStyle current,
}) async {
  var tint = current.tint;
  var shape = current.shape;
  final result = await showModalBottomSheet<AvatarStyle>(
    context: context,
    showDragHandle: true,
    useSafeArea: true,
    isScrollControlled: true,
    builder: (context) => StatefulBuilder(
      builder: (context, setState) => SafeArea(
        top: false,
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Flexible(
              child: SingleChildScrollView(
                padding: const EdgeInsets.fromLTRB(20, 0, 20, 12),
                child: Column(
                  spacing: 12,
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Text(
                      'Оформление аватара',
                      style: Theme.of(context).textTheme.titleLarge,
                    ),
                    Center(
                      child: Avatar(
                        initials: initials,
                        group: group,
                        style: AvatarStyle(tint: tint, shape: shape),
                        size: 96,
                        animateShape: true,
                      ),
                    ),
                    const Text('Цвет фона'),
                    Wrap(
                      spacing: 8,
                      runSpacing: 4,
                      children: [
                        for (final option in AvatarTint.values)
                          ChoiceChip(
                            showCheckmark: false,
                            side: BorderSide(
                              color: tint == option
                                  ? Theme.of(context).colorScheme.primary
                                  : Theme.of(context)
                                        .colorScheme
                                        .outlineVariant,
                              width: tint == option ? 1.8 : 1,
                            ),
                            avatar: CircleAvatar(
                              backgroundColor: option.argb == null
                                  ? Theme.of(context)
                                        .colorScheme
                                        .secondaryContainer
                                  : Color(option.argb!),
                            ),
                            label: Text(option.label),
                            selected: tint == option,
                            onSelected: (_) => setState(() => tint = option),
                          ),
                      ],
                    ),
                    const Text('Форма аватара'),
                    Wrap(
                      spacing: 8,
                      runSpacing: 4,
                      children: [
                        for (final option in AvatarShape.values)
                          ChoiceChip(
                            showCheckmark: false,
                            side: BorderSide(
                              color: shape == option
                                  ? Theme.of(context).colorScheme.primary
                                  : Theme.of(context)
                                        .colorScheme
                                        .outlineVariant,
                              width: shape == option ? 1.8 : 1,
                            ),
                            avatar: Avatar(
                              initials: '',
                              swatch: true,
                              style: AvatarStyle(tint: tint, shape: option),
                              size: 18,
                            ),
                            label: Text(option.label),
                            selected: shape == option,
                            onSelected: (_) => setState(() => shape = option),
                          ),
                      ],
                    ),
                  ],
                ),
              ),
            ),
            Padding(
              padding: const EdgeInsets.fromLTRB(20, 0, 20, 20),
              child: FilledButton(
                style: FilledButton.styleFrom(
                  minimumSize: const Size.fromHeight(48),
                ),
                onPressed: () => Navigator.pop(
                  context,
                  AvatarStyle(tint: tint, shape: shape),
                ),
                child: const Text('Сохранить аватар'),
              ),
            ),
          ],
        ),
      ),
    ),
  );
  if (!context.mounted || result == null) return;
  final saved = await AppControllerScope.of(context)
      .setAvatarStyle(storageKey, result);
  if (!saved && context.mounted) {
    showAppSnackBar(context, 'Не удалось сохранить оформление аватара.');
  }
}
