import 'dart:math';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../core/geo.dart';
import '../../../core/location.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/trust.dart';
import '../../../shared/widgets/ui_components.dart';

/// A place to head for: the user's own mark or a position from the chat.
class _Target {
  const _Target(
    this.name,
    this.lat,
    this.lon,
    this.accuracy,
    this.time, {
    this.mark,
    this.fromPeer = false,
    this.author,
    this.old = false,
  });

  final String name;
  final double lat;
  final double lon;
  final int accuracy;
  final DateTime time;
  final FieldMark? mark;
  final bool fromPeer;
  final String? author;
  final bool old;

  bool same(_Target? other) =>
      other != null &&
      other.lat == lat &&
      other.lon == lon &&
      other.time == time &&
      other.name == name &&
      other.author == author;
}

/// Marks, positions from the chat, direction and distance to them, and GPX.
/// No map: tiles would need the internet the app is built to do without.
class PointsScreen extends StatefulWidget {
  const PointsScreen({super.key});

  @override
  State<PointsScreen> createState() => _PointsScreenState();
}

class _PointsScreenState extends State<PointsScreen> {
  GeoPoint? _here;
  DateTime? _hereAt;
  String? _hereError;
  bool _asked = false;
  bool _locating = false;
  _Target? _selected;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    // Once: the radio's updates also land here, and a refused permission would
    // be asked for again every second.
    if (_asked) return;
    _asked = true;
    _locate();
  }

  Future<void> _locate() async {
    setState(() => _locating = true);
    try {
      final here = await AppControllerScope.of(context).locate();
      if (!mounted) return;
      setState(() {
        _here = here;
        _hereAt = DateTime.now();
        _hereError = null;
      });
    } on LocationUnavailable catch (error) {
      if (mounted) setState(() => _hereError = error.reason);
    } finally {
      if (mounted) setState(() => _locating = false);
    }
  }

  Future<void> _mark(String kind) async {
    final error = await AppControllerScope.of(context).addMark(kind);
    if (!mounted) return;
    showAppSnackBar(
      context,
      error ?? 'Метка «${kMarkLabels[kind]}» поставлена',
    );
  }

  List<_Target> _targets(AppController controller) => [
    for (final m in controller.marks)
      _Target(
        kMarkLabels[m.kind] ?? m.kind,
        m.lat,
        m.lon,
        m.accuracyMeters,
        m.time,
        mark: m,
      ),
    for (final msg in controller.radio.allMessages)
      if (msg.geo case final geo?)
        _Target(
          msg.text.isEmpty
              ? (msg.incoming
                    ? (msg.who != null
                          ? 'Точка (${msg.who})'
                          : 'Точка собеседника')
                    : 'Моя точка')
              : msg.text,
          geo.lat,
          geo.lon,
          geo.accuracyMeters,
          msg.createdAt,
          fromPeer: msg.incoming,
          author: msg.incoming ? msg.who : null,
          old: msg.old,
        ),
  ];

  void _copyGpx(AppController controller, List<_Target> targets) {
    final gpx = buildGpx(
      [
        for (final t in targets)
          (
            name: t.author != null && !t.name.contains(t.author!)
                ? '${t.name} (${t.author})'
                : t.name,
            lat: t.lat,
            lon: t.lon,
          ),
      ],
      [
        for (final m in controller.marks)
          (name: kMarkLabels[m.kind] ?? m.kind, lat: m.lat, lon: m.lon),
      ],
      DateTime.now(),
    );
    Clipboard.setData(ClipboardData(text: gpx));
    showAppSnackBar(context, 'GPX скопирован. Вставьте его в файл .gpx.');
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final theme = Theme.of(context);
    final targets = _targets(controller);
    final route = controller.marks;
    var routeLength = 0.0;
    for (var i = 1; i < route.length; i++) {
      routeLength += distanceMeters(
        route[i - 1].lat,
        route[i - 1].lon,
        route[i].lat,
        route[i].lon,
      );
    }
    final selected = _selected;

    return Scaffold(
      appBar: AppBar(
        title: const Text('Точки и маршрут'),
        actions: [
          IconButton(
            tooltip: 'Скопировать GPX',
            onPressed: targets.isEmpty
                ? null
                : () => _copyGpx(controller, targets),
            icon: const Icon(Icons.file_download_outlined),
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          const SectionHeader('Где я'),
          ListTile(
            leading: const Icon(Icons.my_location),
            title: Text(
              _here == null
                  ? (_hereError ?? (_locating ? 'Определяем…' : 'Нет данных'))
                  : '${_here!.coordinates} ±${_here!.accuracyMeters} м',
            ),
            subtitle: _hereAt == null
                ? null
                : Text('Определено в ${clockTime(_hereAt!)}'),
            trailing: IconButton(
              tooltip: 'Обновить',
              onPressed: _locating ? null : _locate,
              icon: const Icon(Icons.refresh),
            ),
          ),
          if (selected != null && _here != null)
            _Heading(
              here: _here!,
              target: selected,
              onClose: () => setState(() => _selected = null),
            ),
          const SectionHeader('Поставить метку здесь'),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                for (final MapEntry(:key, :value) in kMarkLabels.entries)
                  ActionChip(
                    avatar: const Icon(
                      Icons.add_location_alt_outlined,
                      size: 18,
                    ),
                    label: Text(value),
                    onPressed: () => _mark(key),
                  ),
              ],
            ),
          ),
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 8, 16, 0),
            child: Text(
              'Метки хранятся только в памяти и исчезают вместе с перепиской.',
            ),
          ),
          SectionHeader('Точки (${targets.length})'),
          if (targets.isEmpty)
            const Padding(
              padding: EdgeInsets.all(16),
              child: Text('Поставьте метку или отправьте координаты в чате.'),
            ),
          for (final t in targets)
            ListTile(
              leading: Icon(
                t.fromPeer
                    ? Icons.person_pin_circle_outlined
                    : Icons.place_outlined,
              ),
              title: Text(t.name, maxLines: 1, overflow: TextOverflow.ellipsis),
              subtitle: Text(
                [
                  if (_here != null) _whereFrom(_here!, t),
                  '±${t.accuracy} м',
                  t.old ? 'старая, время неизвестно' : clockTime(t.time),
                  if (t.fromPeer)
                    t.author != null
                        ? 'от: ${t.author}'
                        : 'по данным собеседника',
                ].join(' · '),
              ),
              selected: t.same(selected),
              onTap: () => setState(() => _selected = t),
              trailing: t.mark == null
                  ? null
                  : PopupMenuButton<String>(
                      tooltip: 'Действия с меткой',
                      onSelected: (action) {
                        if (action == 'send') {
                          controller.radio.send(
                            '${t.name} ${encodeGeo(GeoPoint(t.lat, t.lon, t.accuracy))}',
                          );
                          showAppSnackBar(
                            context,
                            'Метка поставлена в очередь на отправку',
                          );
                        } else {
                          controller.removeMark(t.mark!);
                          if (t.same(_selected)) {
                            setState(() => _selected = null);
                          }
                        }
                      },
                      itemBuilder: (_) => const [
                        PopupMenuItem(
                          value: 'send',
                          child: Text('Отправить собеседнику'),
                        ),
                        PopupMenuItem(value: 'remove', child: Text('Удалить')),
                      ],
                    ),
            ),
          if (route.length >= 2) ...[
            const SectionHeader('Маршрут по меткам'),
            ListTile(
              leading: const Icon(Icons.route_outlined),
              title: Text(formatDistance(routeLength)),
              subtitle: Text(
                '${route.length} меток в порядке постановки, по прямой',
              ),
            ),
          ],
          Padding(
            padding: const EdgeInsets.all(16),
            child: Text(
              'Направление указано от истинного севера. Сверяйтесь с компасом: '
              'телефон без движения не знает, куда он повёрнут.',
              style: theme.textTheme.bodySmall,
            ),
          ),
        ],
      ),
    );
  }
}

String _whereFrom(GeoPoint here, _Target t) {
  final d = distanceMeters(here.lat, here.lon, t.lat, t.lon);
  if (d < here.accuracyMeters + t.accuracy) return 'рядом';
  final b = bearingDegrees(here.lat, here.lon, t.lat, t.lon);
  return '${formatDistance(d)}, ${b.round()}°';
}

class _Heading extends StatelessWidget {
  const _Heading({
    required this.here,
    required this.target,
    required this.onClose,
  });

  final GeoPoint here;
  final _Target target;
  final VoidCallback onClose;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final bearing = bearingDegrees(here.lat, here.lon, target.lat, target.lon);
    final distance = distanceMeters(here.lat, here.lon, target.lat, target.lon);
    // Both positions are uncertain; nearer than that the direction means nothing.
    final uncertain = distance < here.accuracyMeters + target.accuracy;
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Row(
          children: [
            SizedBox(
              width: 96,
              height: 96,
              child: Stack(
                alignment: Alignment.center,
                children: [
                  Positioned(
                    top: 0,
                    child: Text('С', style: theme.textTheme.labelLarge),
                  ),
                  Container(
                    width: 72,
                    height: 72,
                    decoration: BoxDecoration(
                      shape: BoxShape.circle,
                      border: Border.all(color: theme.colorScheme.outline),
                    ),
                  ),
                  if (!uncertain)
                    Transform.rotate(
                      angle: bearing * pi / 180,
                      child: Icon(
                        Icons.navigation,
                        size: 40,
                        color: theme.colorScheme.onSurface,
                      ),
                    ),
                ],
              ),
            ),
            const SizedBox(width: 16),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(target.name, style: theme.textTheme.titleMedium),
                  Text(
                    formatDistance(distance),
                    style: theme.textTheme.headlineSmall,
                  ),
                  Text(
                    uncertain
                        ? 'Вы рядом: ближе, чем точность координат'
                        : 'Азимут ${bearing.round()}° (${compassPoint(bearing)})',
                  ),
                  if (target.fromPeer)
                    Text(
                      target.author != null
                          ? 'Координаты от: ${target.author}'
                          : 'Координаты прислал собеседник',
                    ),
                ],
              ),
            ),
            IconButton(
              tooltip: 'Закрыть',
              onPressed: onClose,
              icon: const Icon(Icons.close),
            ),
          ],
        ),
      ),
    );
  }
}
