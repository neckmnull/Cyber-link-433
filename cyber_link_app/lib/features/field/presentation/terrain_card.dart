import 'dart:math';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_math.dart';
import '../../../core/geo.dart';
import '../../../core/terrain.dart';
import 'field_screen.dart';

/// The ground between me and the friend, or between the ends of the route.
class TerrainCard extends StatelessWidget {
  const TerrainCard({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final here = controller.here;
    final friend = controller.places.where((p) => !p.sos).firstOrNull;
    final route = controller.route;
    final toFriend = here != null && friend != null;
    final (from, to) = toFriend
        ? (here, friend.point)
        : route.length > 1
        ? (route.first, route.last)
        : (null, null);
    return FieldPanel(
      title: 'Профиль рельефа и зона Френеля',
      children: [
        if (from == null || to == null)
          const Text(
            'Нужны моя точка и точка собеседника или две точки маршрута на '
            'карте.',
          )
        else
          FutureBuilder<Terrain>(
            future: Terrain.load(),
            builder: (context, loaded) {
              final terrain = loaded.data;
              if (terrain == null) return const LinearProgressIndicator();
              final profile = TerrainProfile.between(terrain, from, to);
              return profile == null
                  ? const Text(
                      'Высоты есть только для района Сириуса и Красной Поляны: '
                      '43,3–43,8° с. ш., 39,7–40,5° в. д.',
                    )
                  : _Profile(
                      profile,
                      toFriend
                          ? 'До точки: ${friend.name}'
                          : 'Между концами маршрута',
                    );
            },
          ),
      ],
    );
  }
}

class _Profile extends StatelessWidget {
  const _Profile(this.profile, this.title);

  final TerrainProfile profile;
  final String title;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    final (verdict, advice) = switch (profile) {
      _ when profile.closed => (
        'Гора закрывает прямую видимость',
        'Поднимитесь выше или поставьте третью рацию на перевале.',
      ),
      _ when profile.clearance < .6 => (
        'Земля задевает зону Френеля',
        'Поднимите рацию выше, попробуйте дальний режим.',
      ),
      _ => (
        'Прямая видимость открыта',
        profile.km > 2.5
            ? 'Для такого расстояния лучше дальний режим.'
            : 'Хватит обычного режима.',
      ),
    };
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      spacing: 10,
      children: [
        Text(
          '$title, ${formatDistance(profile.km * 1000)}',
          style: theme.textTheme.labelLarge,
        ),
        Row(
          crossAxisAlignment: CrossAxisAlignment.start,
          spacing: 8,
          children: [
            Icon(
              profile.clearance < .6
                  ? Icons.landscape_outlined
                  : Icons.check_circle_outline,
              color: profile.closed ? colors.error : colors.primary,
            ),
            Expanded(child: Text('$verdict. $advice')),
          ],
        ),
        Semantics(
          image: true,
          label: 'Разрез земли между двумя точками',
          child: ClipRRect(
            borderRadius: BorderRadius.circular(16),
            child: SizedBox(
              height: 140,
              child: CustomPaint(painter: _ProfilePainter(profile, colors)),
            ),
          ),
        ),
        Wrap(
          spacing: 16,
          runSpacing: 6,
          children: [
            for (final (label, value) in [
              ('Потери на препятствии', '${decimal(profile.lossDb)} дБ'),
              (
                'Зона свободна на',
                '${(profile.clearance * 100).round().clamp(0, 100)}%',
              ),
              ('Радиус зоны', '${decimal(fresnelRadius(profile.km))} м'),
              (
                'Потери в воздухе',
                '${decimal(freeSpaceLossDb(profile.km))} дБ',
              ),
            ])
              Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(label, style: theme.textTheme.labelMedium),
                  Text(value, style: theme.textTheme.titleSmall),
                ],
              ),
          ],
        ),
        Text(
          'Высоты SRTM (NASA/USGS), шаг сетки около 150 м. Дома, деревья и '
          'узкие гребни не видны, рации считаются поднятыми на 2 м. '
          'Проверяйте связь на месте.',
          style: theme.textTheme.bodySmall,
        ),
      ],
    );
  }
}

class _ProfilePainter extends CustomPainter {
  const _ProfilePainter(this.profile, this.colors);

  final TerrainProfile profile;
  final ColorScheme colors;

  @override
  void paint(Canvas canvas, Size size) {
    final samples = profile.samples;
    final low = samples
        .map((s) => min(s.ground, s.sight - s.radius))
        .reduce(min);
    final high = samples
        .map((s) => max(s.ground, s.sight + s.radius))
        .reduce(max);
    final span = max(20.0, (high - low) * 1.15);
    Offset at(TerrainSample s, double height) => Offset(
      10 + s.fraction * (size.width - 20),
      size.height - 10 - (height - low) / span * (size.height - 20),
    );
    List<Offset> line(double Function(TerrainSample) height) => [
      for (final s in samples) at(s, height(s)),
    ];
    Paint pen(Color color, double width) => Paint()
      ..color = color
      ..strokeWidth = width
      ..style = PaintingStyle.stroke;

    final ground = line((s) => s.ground);
    final zone = [
      ...line((s) => s.sight + s.radius),
      ...line((s) => s.sight - s.radius).reversed,
    ];
    canvas
      ..drawRect(
        Offset.zero & size,
        Paint()..color = colors.surfaceContainerLowest,
      )
      ..drawPath(
        Path()..addPolygon(zone, true),
        Paint()..color = colors.primary.withValues(alpha: .22),
      )
      ..drawPath(
        Path()..addPolygon([
          Offset(10, size.height),
          ...ground,
          Offset(size.width - 10, size.height),
        ], true),
        Paint()..color = colors.secondaryContainer,
      )
      ..drawPath(Path()..addPolygon(ground, false), pen(colors.secondary, 2.5));
    final start = at(samples.first, samples.first.sight);
    final end = at(samples.last, samples.last.sight);
    canvas
      ..drawLine(start, end, pen(colors.primary, 2.5))
      ..drawCircle(start, 5, Paint()..color = colors.primary)
      ..drawCircle(end, 5, Paint()..color = colors.error);
  }

  @override
  bool shouldRepaint(_ProfilePainter old) =>
      old.profile != profile || old.colors != colors;
}
