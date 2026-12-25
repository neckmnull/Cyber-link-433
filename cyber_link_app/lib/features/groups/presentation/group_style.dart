import 'dart:math';

import 'package:flutter/material.dart';

import '../../../shared/models/message.dart';
import '../../../shared/models/node_state.dart';

typedef GroupStatusDisplay = ({IconData? icon, String label, String semantics});

double _contrastRatio(Color a, Color b) {
  final la = a.computeLuminance();
  final lb = b.computeLuminance();
  return (max(la, lb) + 0.05) / (min(la, lb) + 0.05);
}

/// Deterministic theme color for an author name, adjusted for >= 4.5:1 contrast
/// on incoming message bubbles across all palettes.
Color groupAuthorColor(String name, ColorScheme colors) {
  var hash = 2166136261;
  for (final unit in name.codeUnits) {
    hash ^= unit;
    hash = (hash * 16777619) & 0x7fffffff;
  }
  final candidates = <Color>[
    colors.primary,
    colors.tertiary,
    colors.error,
    Color.lerp(colors.primary, colors.tertiary, 0.5)!,
    Color.lerp(colors.primary, colors.error, 0.5)!,
    Color.lerp(colors.tertiary, colors.error, 0.5)!,
    colors.secondary,
    colors.onSurface,
  ];
  final bg = colors.surfaceContainerHighest;
  final base = candidates[hash % candidates.length];
  if (_contrastRatio(base, bg) >= 4.5) return base;
  for (var step = 1; step <= 10; step++) {
    final blended = Color.lerp(base, colors.onSurface, step / 10)!;
    if (_contrastRatio(blended, bg) >= 4.5) return blended;
  }
  return colors.onSurface;
}

/// Compact bubble footer and full screen-reader label for an outgoing group
/// message. Checkmarks are omitted when showing member confirmation counts.
GroupStatusDisplay groupStatusDisplay(ChatMessage message) {
  final got = message.got;
  final of = message.of;
  final hasCounts = got != null && of != null;
  return switch (message.status) {
    MessageStatus.queued => (
      icon: Icons.schedule,
      label: 'В очереди',
      semantics: 'В очереди',
    ),
    MessageStatus.transmitting => (
      icon: Icons.cell_tower,
      label: hasCounts ? '$got из $of' : 'Передаётся',
      semantics: hasCounts
          ? 'Передаётся, подтвердили $got из $of'
          : 'Передаётся',
    ),
    MessageStatus.partial => (
      icon: hasCounts ? null : Icons.warning_amber_outlined,
      label: hasCounts ? '$got из $of' : 'Дошло не всем',
      semantics: hasCounts
          ? 'Дошло не всем: подтвердили $got из $of'
          : 'Дошло не всем',
    ),
    MessageStatus.delivered => (
      icon: null,
      label: 'дошло всем',
      semantics: hasCounts
          ? 'Дошло всем: подтвердили $got из $of'
          : 'Дошло всем',
    ),
    MessageStatus.failed => (
      icon: Icons.error_outline,
      label: 'Не доставлено',
      semantics: 'Не доставлено',
    ),
    MessageStatus.received => (
      icon: Icons.call_received,
      label: 'Получено',
      semantics: 'Получено',
    ),
    MessageStatus.unknown => (
      icon: Icons.help_outline,
      label: 'Статус неизвестен',
      semantics: 'Статус неизвестен',
    ),
  };
}

String formatGroupSeen(int seconds) {
  if (seconds < 5) return 'слышали только что';
  if (seconds < 60) return 'слышали $seconds с назад';
  if (seconds < 3600) return 'слышали ${seconds ~/ 60} мин назад';
  if (seconds < 86400) return 'слышали ${seconds ~/ 3600} ч назад';
  return 'слышали ${seconds ~/ 86400} дн назад';
}

String groupMemberSubtitle(GroupState group, GroupMember member) {
  final parts = <String>[
    if (member.index == group.me) 'это вы',
    if (member.index == 0) 'создатель',
    if (member.index != group.me) ...[
      if (member.confirmed == false) 'ждём подтверждения',
      if (member.lastSeenSeconds case final sec?)
        formatGroupSeen(sec)
      else if (member.confirmed != false)
        'ещё не слышали',
    ],
  ];
  return parts.join(' · ');
}
