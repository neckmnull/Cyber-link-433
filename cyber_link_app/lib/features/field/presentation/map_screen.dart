import 'dart:math';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/geo.dart';
import '../../../core/terrain.dart';
import '../../../shared/models/message.dart';
import '../../../shared/widgets/ui_components.dart';
import 'map_view.dart';
import 'route_export.dart';

/// Draws marks and a route on the map, sends them and saves them as GPX.
class MapScreen extends StatefulWidget {
  const MapScreen({super.key});

  @override
  State<MapScreen> createState() => _MapScreenState();
}

class _MapScreenState extends State<MapScreen> {
  /// What a tap puts on the map; null: the next point of the route.
  String? _kind;

  Future<void> _tap(double lat, double lon) async {
    final controller = AppControllerScope.of(context);
    final kind = _kind;
    if (kind == null) {
      controller.extendRoute(GeoPoint(lat, lon, 0));
      return;
    }
    final caption = await showDialog<String>(
      context: context,
      builder: (_) => _CaptionDialog(kMarkLabels[kind]!),
    );
    if (caption != null) controller.placeMark(kind, lat, lon, caption);
  }

  Future<void> _clear() async {
    final controller = AppControllerScope.of(context);
    final confirmed = await showConfirmation(
      context,
      title: 'Очистить карту?',
      message: 'Маршрут и все ваши метки исчезнут из телефона.',
      confirmLabel: 'Очистить',
      danger: true,
    );
    if (confirmed) controller.clearMap();
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final empty = controller.route.isEmpty && controller.marks.isEmpty;
    return Scaffold(
      appBar: AppBar(
        title: const Text('Карта'),
        actions: [
          IconButton(
            tooltip: 'Сохранить GPX',
            onPressed: empty ? null : () => exportMap(context),
            icon: const Icon(Icons.file_download_outlined),
          ),
          IconButton(
            tooltip: 'Отправить карту',
            onPressed: empty ? null : () => sendMap(context),
            icon: const Icon(Icons.send_outlined),
          ),
        ],
      ),
      body: SafeArea(
        child: Column(
          children: [
            _Strip(
              children: [
                for (final MapEntry(key: kind, value: label)
                    in <String?, String>{
                      null: 'Маршрут',
                      ...kMarkLabels,
                    }.entries)
                  ChoiceChip(
                    avatar: Icon(
                      kind == null ? Icons.route_outlined : Icons.circle,
                      size: kind == null ? 18 : 14,
                      color: kind == null ? null : markColor(kind),
                    ),
                    showCheckmark: false,
                    label: Text(label),
                    selected: _kind == kind,
                    onSelected: (_) => setState(() => _kind = kind),
                  ),
              ],
            ),
            Expanded(child: MapView(onTap: _tap)),
            Padding(
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
              child: RouteSummary(controller: controller),
            ),
            _Strip(
              children: [
                OutlinedButton(
                  onPressed: controller.route.isEmpty
                      ? null
                      : controller.shortenRoute,
                  child: const Text('Убрать последнюю точку'),
                ),
                OutlinedButton(
                  onPressed: empty ? null : _clear,
                  child: const Text('Очистить'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

class _Strip extends StatelessWidget {
  const _Strip({required this.children});

  final List<Widget> children;

  @override
  Widget build(BuildContext context) => SingleChildScrollView(
    scrollDirection: Axis.horizontal,
    padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
    child: Row(spacing: 8, children: children),
  );
}

/// Length, climb and time of the drawn route.
class RouteSummary extends StatelessWidget {
  const RouteSummary({super.key, required this.controller});

  final AppController controller;

  @override
  Widget build(BuildContext context) {
    final route = controller.route;
    if (route.length < 2) {
      return Text(
        'Меток: ${controller.marks.length}. Чтобы нарисовать маршрут, выберите '
        '«Маршрут» и касайтесь карты.',
      );
    }
    var metres = 0.0;
    for (var i = 1; i < route.length; i++) {
      metres += distanceMeters(
        route[i - 1].lat,
        route[i - 1].lon,
        route[i].lat,
        route[i].lon,
      );
    }
    return FutureBuilder<Terrain>(
      future: Terrain.load(),
      builder: (context, loaded) {
        final climb = loaded.data?.climb(route);
        // 5 km an hour and ten minutes for every 100 m up.
        final minutes = max(1, (metres * .012 + (climb ?? 0) * .1).round());
        return Text(
          [
            'Точек ${route.length}',
            formatDistance(metres),
            if (climb != null) 'подъём ${climb.round()} м',
            minutes < 60
                ? 'около $minutes мин пешком'
                : 'около ${_hours(minutes)} пешком',
          ].join(' · '),
        );
      },
    );
  }
}

String _hours(int minutes) => [
  '${minutes ~/ 60} ч',
  if (minutes % 60 > 0) '${minutes % 60} мин',
].join(' ');

/// Asks which chat gets the map and puts it into the queue.
Future<void> sendMap(BuildContext context, {bool? group}) async {
  final controller = AppControllerScope.of(context);
  final radio = controller.radio;
  final List<String> texts;
  try {
    texts = controller.routeTexts();
  } on FormatException catch (error) {
    showAppSnackBar(context, error.message);
    return;
  }
  final friend = radio.node?.e2ee == true;
  final team = radio.node?.group;
  if (!friend && team == null) {
    showAppSnackBar(context, 'Сначала выполните сопряжение.');
    return;
  }
  final toGroup = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      scrollable: true,
      title: const Text('Отправить карту?'),
      content: Text(
        'Маршрут и метки уйдут ${texts.length} сообщениями подряд. '
        'Получатель откроет их в приложении одной кнопкой, на экране самой '
        'рации они видны набором букв.',
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Отмена'),
        ),
        if (team != null && group != false)
          FilledButton.tonal(
            onPressed: () => Navigator.of(context).pop(true),
            child: Text('В группу ${team.name}'),
          ),
        if (friend && group != true)
          FilledButton(
            onPressed: () => Navigator.of(context).pop(false),
            child: Text('Кому: ${controller.peerName}'),
          ),
      ],
    ),
  );
  if (toGroup == null) return;
  for (final text in texts) {
    radio.sendField(text, group: toGroup);
  }
  if (context.mounted) {
    showAppSnackBar(context, 'Карта поставлена в очередь на отправку');
  }
}

class _CaptionDialog extends StatefulWidget {
  const _CaptionDialog(this.label);

  final String label;

  @override
  State<_CaptionDialog> createState() => _CaptionDialogState();
}

class _CaptionDialogState extends State<_CaptionDialog> {
  final _caption = TextEditingController();

  @override
  void dispose() {
    _caption.dispose();
    super.dispose();
  }

  void _save() => Navigator.of(context).pop(cleanText(_caption.text, 60));

  @override
  Widget build(BuildContext context) => AlertDialog(
    scrollable: true,
    title: Text(widget.label),
    content: TextField(
      controller: _caption,
      autofocus: true,
      maxLength: 60,
      textInputAction: TextInputAction.done,
      onSubmitted: (_) => _save(),
      decoration: const InputDecoration(
        labelText: 'Подпись',
        helperText: 'Можно оставить пустой',
      ),
    ),
    actions: [
      TextButton(
        onPressed: () => Navigator.of(context).pop(),
        child: const Text('Отмена'),
      ),
      FilledButton(onPressed: _save, child: const Text('Поставить')),
    ],
  );
}
