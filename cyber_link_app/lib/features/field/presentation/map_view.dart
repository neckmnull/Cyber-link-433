import 'dart:math';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../shared/models/message.dart';
import '../../../shared/models/trust.dart';

// The same drawing as frontend/companion/js/offline_map.js: tiles would need the
// internet the app is built to do without.
const _coast = <(double, double)>[
  (43.62, 39.78), (43.585, 39.8), (43.55, 39.825), (43.52, 39.855), //
  (43.49, 39.875), (43.46, 39.893), (43.437, 39.908), (43.425, 39.92),
  (43.412, 39.935), (43.402, 39.95), (43.392, 39.965), (43.386, 39.985),
  (43.383, 40.003), (43.37, 40.03), (43.35, 40.07), (43.33, 40.1),
];
const _sea = [..._coast, (43.3, 40.1), (43.3, 39.7), (43.62, 39.7)];
const _river = <(double, double)>[
  (43.4185, 39.932), (43.435, 39.955), (43.46, 39.975), (43.49, 39.99), //
  (43.52, 40.02), (43.555, 40.06), (43.585, 40.09), (43.615, 40.12),
  (43.645, 40.155), (43.672, 40.19), (43.678, 40.215), (43.682, 40.26),
  (43.675, 40.3), (43.66, 40.34),
];
const _road = <(double, double)>[
  (43.428, 39.923), (43.44, 39.95), (43.47, 39.985), (43.5, 40.005), //
  (43.528, 40.03), (43.56, 40.07), (43.59, 40.1), (43.62, 40.128),
  (43.65, 40.165), (43.6797, 40.2058), (43.687, 40.262), (43.672, 40.297),
];
const _towns = <(String, double, double)>[
  ('Сириус', 43.4045, 39.956),
  ('Адлер', 43.428, 39.923),
  ('Хоста', 43.517, 39.866),
  ('Казачий Брод', 43.528, 40.03),
  ('Красная Поляна', 43.6797, 40.2058),
  ('Роза Хутор', 43.672, 40.297),
];
const _peaks = <(String, double, double)>[
  ('Аибга 2462 м', 43.633, 40.285),
  ('Ачишхо 2391 м', 43.718, 40.115),
  ('Ахун 663 м', 43.548, 39.845),
];

const _region = (lat: 43.54, lon: 40.08, scale: 480.0);

Color markColor(String kind) => switch (kind) {
  'camp' => const Color(0xFFB07A00),
  'water' => const Color(0xFF1F7FC4),
  'hazard' => const Color(0xFFD03B32),
  'relay' => const Color(0xFF2B8A4B),
  _ => const Color(0xFF6B7280),
};

/// Sketch of the area with me, the others, the marks and the route. Drag it,
/// pinch it; a tap gives [onTap] the place. Without [onTap] it only shows.
class MapView extends StatefulWidget {
  const MapView({super.key, this.onTap});

  final void Function(double lat, double lon)? onTap;

  @override
  State<MapView> createState() => _MapViewState();
}

class _MapViewState extends State<MapView> {
  double _lat = _region.lat;
  double _lon = _region.lon;

  /// Pixels in a degree of longitude.
  double _scale = _region.scale;
  double _scaleBefore = 0;
  bool _placed = false;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    // Once: the map must not jump away from under the finger.
    final controller = AppControllerScope.of(context);
    final first =
        controller.here ??
        controller.places.firstOrNull?.point ??
        controller.route.firstOrNull;
    if (_placed || first == null) return;
    _placed = true;
    _show(first);
  }

  void _show(GeoPoint point) {
    _lat = point.lat;
    _lon = point.lon;
    _scale = 9000;
  }

  double get _scaleLat => _scale / max(.08, cos(_lat * pi / 180));

  void _zoom(double by) =>
      setState(() => _scale = (_scale * by).clamp(300, 400000));

  void _move(Offset by) {
    _lon = (_lon - by.dx / _scale).clamp(-180, 180);
    _lat = (_lat + by.dy / _scaleLat).clamp(-85, 85);
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final onTap = widget.onTap;
    final picture = LayoutBuilder(
      builder: (context, box) {
        final size = box.biggest;
        final paint = CustomPaint(
          size: size,
          painter: _MapPainter(
            lat: _lat,
            lon: _lon,
            scale: _scale,
            scaleLat: _scaleLat,
            colors: Theme.of(context).colorScheme,
            font: Theme.of(context).textTheme.labelMedium?.fontFamily,
            fontSize: min(20, MediaQuery.textScalerOf(context).scale(12)),
            here: controller.here,
            places: controller.places,
            marks: controller.marks,
            route: controller.route,
          ),
        );
        if (onTap == null) return paint;
        return GestureDetector(
          onTapUp: (tap) {
            final by = tap.localPosition - size.center(Offset.zero);
            final lat = _lat - by.dy / _scaleLat, lon = _lon + by.dx / _scale;
            if (lat.abs() <= 90 && lon.abs() <= 180) onTap(lat, lon);
          },
          onScaleStart: (_) => _scaleBefore = _scale,
          onScaleUpdate: (move) => setState(() {
            _scale = (_scaleBefore * move.scale).clamp(300, 400000);
            _move(move.focalPointDelta);
          }),
          child: paint,
        );
      },
    );
    final map = Semantics(
      image: true,
      label: 'Схема района Сириус — Красная Поляна',
      child: ClipRect(child: picture),
    );
    if (onTap == null) return map;
    return Stack(
      children: [
        Positioned.fill(child: map),
        PositionedDirectional(
          end: 8,
          top: 8,
          child: Column(
            spacing: 8,
            children: [
              for (final (icon, tooltip, action) in [
                (Icons.add, 'Приблизить', () => _zoom(1.6)),
                (Icons.remove, 'Отдалить', () => _zoom(.625)),
                (
                  Icons.zoom_out_map,
                  'Весь район',
                  () => setState(() {
                    _lat = _region.lat;
                    _lon = _region.lon;
                    _scale = _region.scale;
                  }),
                ),
                if (controller.here case final here?)
                  (
                    Icons.my_location,
                    'Где я',
                    () => setState(() => _show(here)),
                  ),
              ])
                IconButton.filledTonal(
                  tooltip: tooltip,
                  onPressed: action,
                  icon: Icon(icon),
                ),
            ],
          ),
        ),
      ],
    );
  }
}

class _MapPainter extends CustomPainter {
  _MapPainter({
    required this.lat,
    required this.lon,
    required this.scale,
    required this.scaleLat,
    required this.colors,
    required this.font,
    required this.fontSize,
    required this.here,
    required this.places,
    required this.marks,
    required this.route,
  });

  final double lat, lon, scale, scaleLat;
  final ColorScheme colors;
  final String? font;
  final double fontSize;
  final GeoPoint? here;
  final List<KnownPlace> places;
  final List<FieldMark> marks;
  final List<GeoPoint> route;

  @override
  void paint(Canvas canvas, Size size) {
    Offset at(double pointLat, double pointLon) => Offset(
      size.width / 2 + (pointLon - lon) * scale,
      size.height / 2 - (pointLat - lat) * scaleLat,
    );
    Path path(List<(double, double)> points, {bool close = false}) =>
        Path()..addPolygon([for (final (a, b) in points) at(a, b)], close);
    Paint pen(Color color, double width) => Paint()
      ..color = color
      ..strokeWidth = width
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round
      ..style = PaintingStyle.stroke;
    final land = colors.surfaceContainerLow;
    final view = Offset.zero & size;

    void label(String text, Offset place, Color color, {bool bold = false}) {
      if (!view.inflate(60).contains(place)) return;
      TextPainter painter(Paint? halo) => TextPainter(
        text: TextSpan(
          text: text,
          style: TextStyle(
            fontFamily: font,
            color: halo == null ? color : null,
            foreground: halo,
            fontSize: fontSize,
            fontWeight: bold ? FontWeight.w700 : FontWeight.w500,
          ),
        ),
        textDirection: TextDirection.ltr,
        maxLines: 1,
        ellipsis: '…',
      )..layout(maxWidth: 170);
      for (final text in [painter(pen(land, 3)), painter(null)]) {
        text
          ..paint(canvas, place)
          ..dispose();
      }
    }

    void dot(Offset place, Color color, {double radius = 6}) => canvas
      ..drawCircle(place, radius + 2, Paint()..color = land)
      ..drawCircle(place, radius, Paint()..color = color);

    canvas
      ..clipRect(view)
      ..drawColor(land, BlendMode.src)
      ..drawPath(
        path(_sea, close: true),
        Paint()
          ..color = Color.alphaBlend(
            colors.primary.withValues(alpha: .2),
            land,
          ),
      )
      ..drawPath(path(_coast), pen(colors.outline, 1.5))
      ..drawPath(path(_river), pen(colors.primary.withValues(alpha: .5), 2.5))
      ..drawPath(path(_road), pen(colors.outlineVariant, 2));
    for (final (name, a, b) in _peaks) {
      final top = at(a, b);
      canvas.drawPath(
        Path()..addPolygon([
          top + const Offset(0, -7),
          top + const Offset(6, 4),
          top + const Offset(-6, 4),
        ], true),
        Paint()..color = colors.onSurfaceVariant,
      );
      label(name, top + const Offset(9, -7), colors.onSurfaceVariant);
    }
    for (final (name, a, b) in _towns) {
      final town = at(a, b);
      canvas.drawRect(
        Rect.fromCircle(center: town, radius: 3),
        Paint()..color = colors.onSurface,
      );
      label(name, town + const Offset(7, -7), colors.onSurface);
    }

    // People go above their dot: to the right there may be the name of a town.
    final above = Offset(-fontSize / 3, -fontSize - 14);

    if (route.length > 1) {
      canvas.drawPath(
        path([for (final p in route) (p.lat, p.lon)]),
        pen(colors.primary, 4),
      );
    }
    for (final p in route) {
      dot(at(p.lat, p.lon), colors.primary, radius: 4);
    }
    for (final m in marks) {
      final place = at(m.lat, m.lon);
      dot(place, markColor(m.kind));
      label(
        m.title,
        place + const Offset(10, -8),
        colors.onSurface,
        bold: true,
      );
    }
    if (here case final here?) {
      for (final p in places) {
        canvas.drawLine(
          at(here.lat, here.lon),
          at(p.point.lat, p.point.lon),
          pen(colors.outline, 1.5),
        );
      }
    }
    for (final p in places) {
      final place = at(p.point.lat, p.point.lon);
      final color = p.sos ? colors.error : colors.tertiary;
      dot(place, color, radius: 7);
      label(p.name, place + above, colors.onSurface, bold: true);
    }
    if (here case final here?) {
      final place = at(here.lat, here.lon);
      dot(place, colors.primary, radius: 7);
      label('Я', place + above, colors.onSurface, bold: true);
    }

    // The longest round distance that fits into a third of the width.
    final metre = scale / (111320 * max(.08, cos(lat * pi / 180)));
    final most = size.width / 3 / metre;
    final ten = pow(10, (log(most) / ln10).floor()).toDouble();
    final length =
        ten *
        (most >= 5 * ten
            ? 5
            : most >= 2 * ten
            ? 2
            : 1);
    final right = Offset(size.width - 12, size.height - 12);
    canvas.drawLine(
      right,
      right - Offset(length * metre, 0),
      pen(colors.onSurface, 2),
    );
    label(
      length >= 1000 ? '${(length / 1000).round()} км' : '${length.round()} м',
      right - Offset(length * metre, fontSize + 6),
      colors.onSurface,
    );
  }

  @override
  bool shouldRepaint(_MapPainter old) => true;
}
