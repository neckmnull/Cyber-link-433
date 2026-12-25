import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/backend/route_codec.dart';
import '../../../shared/models/message.dart';
import '../../../shared/widgets/ui_components.dart';

/// A map from the chat: how much of it has come, and a button to open it.
class RouteMessage extends StatelessWidget {
  const RouteMessage({
    super.key,
    required this.message,
    required this.textColor,
  });

  final ChatMessage message;
  final Color textColor;

  Future<void> _open(BuildContext context, FieldRoute route) async {
    final controller = AppControllerScope.of(context);
    if (controller.marks.isNotEmpty || controller.route.isNotEmpty) {
      final confirmed = await showConfirmation(
        context,
        title: 'Заменить карту?',
        message: 'Ваши метки и маршрут заменятся присланными.',
        confirmLabel: 'Заменить',
      );
      if (!confirmed) return;
    }
    controller.openRoute(route);
    if (context.mounted) Navigator.of(context).pushNamed('/map');
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final note = message.field! as RouteNote;
    final parts = controller.routeParts(message);
    final failed = [
      for (final m in parts)
        if (m.status.canRetry && !m.incoming) m,
    ];
    final route = decodeRoute(note, [
      for (final m in parts) m.field! as RoutePart,
    ]);
    final done = message.incoming
        ? parts.map((m) => (m.field! as RoutePart).number).toSet().length
        : parts.where((m) => m.status == MessageStatus.delivered).length;
    final button = OutlinedButton.styleFrom(foregroundColor: textColor);
    return DefaultTextStyle.merge(
      style: TextStyle(color: textColor),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: 6,
        children: [
          Row(
            mainAxisSize: MainAxisSize.min,
            spacing: 8,
            children: [
              Icon(Icons.map_outlined, size: 18, color: textColor),
              Flexible(
                child: Text(
                  note.preview,
                  style: Theme.of(context).textTheme.titleSmall
                      ?.copyWith(color: textColor),
                ),
              ),
            ],
          ),
          Text(
            '${message.incoming ? 'Пришло' : 'Доставлено'} частей: '
            '$done из ${note.parts}',
          ),
          if (message.incoming && route == null && done == note.parts)
            const Text('Карта повреждена. Попросите отправить её ещё раз.'),
          if (failed.isNotEmpty)
            OutlinedButton(
              style: button,
              onPressed: () {
                for (final m in failed) {
                  controller.radio.retry(m.id);
                }
              },
              child: const Text('Повторить недошедшие'),
            ),
          if (message.incoming && route != null)
            OutlinedButton(
              style: button,
              onPressed: () => _open(context, route),
              child: const Text('Открыть на карте'),
            ),
        ],
      ),
    );
  }
}
