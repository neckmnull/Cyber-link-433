import 'dart:math';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/geo.dart';
import '../../../core/phone.dart';
import '../../../shared/widgets/ui_components.dart';
import 'field_screen.dart';

/// Where the phone points and where the friend is.
class CompassCard extends StatefulWidget {
  const CompassCard({super.key, required this.active});

  final bool active;

  @override
  State<CompassCard> createState() => _CompassCardState();
}

class _CompassCardState extends State<CompassCard> with WidgetsBindingObserver {
  late Compass _compass;
  bool _enabled = false;
  bool _foreground = true;
  bool _locating = false;
  String? _target;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    _compass = AppControllerScope.of(context).compass;
  }

  @override
  void didUpdateWidget(CompassCard old) {
    super.didUpdateWidget(old);
    // Listeners of the compass must not be told during a build.
    if (old.active != widget.active) {
      WidgetsBinding.instance.addPostFrameCallback((_) => _listen());
    }
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    _foreground = state == AppLifecycleState.resumed;
    _listen();
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    final compass = _compass;
    WidgetsBinding.instance.addPostFrameCallback((_) => compass.stop(this));
    super.dispose();
  }

  void _listen() {
    if (!mounted) return;
    if (!_enabled || !_foreground || !widget.active) {
      _compass.stop(this);
      return;
    }
    _compass.start(
      this,
      onError: (reason) {
        if (!mounted) return;
        setState(() => _enabled = false);
        showAppSnackBar(context, reason);
      },
    );
  }

  Future<void> _locate() async {
    setState(() => _locating = true);
    final error = await AppControllerScope.of(context).findMe();
    if (!mounted) return;
    setState(() => _locating = false);
    if (error != null) showAppSnackBar(context, error);
  }

  Future<void> _sendMine() async {
    final error = await AppControllerScope.of(context).sendLocation();
    if (!mounted) return;
    showAppSnackBar(context, error ?? 'Ваша точка поставлена в очередь');
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final colors = Theme.of(context).colorScheme;
    final here = controller.here;
    final places = controller.places;
    final target =
        places.where((p) => p.name == _target).firstOrNull ??
        places.firstOrNull;
    final bearing = here == null || target == null
        ? null
        : bearingDegrees(
            here.lat,
            here.lon,
            target.point.lat,
            target.point.lon,
          );
    final distance = here == null || target == null
        ? null
        : distanceMeters(
            here.lat,
            here.lon,
            target.point.lat,
            target.point.lon,
          );
    return FieldPanel(
      title: 'Компас',
      color: colors.primaryContainer,
      children: [
        ValueListenableBuilder<double?>(
          valueListenable: controller.compass,
          builder: (context, heading, _) => Column(
            spacing: 8,
            children: [
              CompassDial(
                heading: heading,
                bearing: bearing,
                ink: colors.onPrimaryContainer,
              ),
              Text(
                _course(heading),
                textAlign: TextAlign.center,
                style: Theme.of(context).textTheme.titleMedium
                    ?.copyWith(color: colors.onPrimaryContainer),
              ),
            ],
          ),
        ),
        DefaultTextStyle.merge(
          style: TextStyle(color: colors.onPrimaryContainer),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            spacing: 4,
            children: [
              if (target != null && distance != null)
                Text(
                  '${target.name}: ${formatDistance(distance)}, азимут '
                  '${bearing!.round() % 360}° (${compassPoint(bearing)})',
                  style: const TextStyle(fontWeight: FontWeight.w700),
                ),
              if (target != null)
                Text(
                  'Точка ${target.point.coordinates}, '
                  '${target.old ? 'время неизвестно' : clockTime(target.time)}',
                ),
              Text(
                here == null
                    ? 'Чтобы узнать направление, определите свою точку.'
                    : 'Моя точка ${here.coordinates} ±${here.accuracyMeters} м',
              ),
              if (target == null)
                const Text('Собеседник ещё не присылал свою точку.'),
            ],
          ),
        ),
        if (places.length > 1)
          Wrap(
            spacing: 8,
            children: [
              for (final p in places)
                ChoiceChip(
                  label: Text(p.name),
                  selected: p.name == target?.name,
                  onSelected: (_) => setState(() => _target = p.name),
                ),
            ],
          ),
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            FilledButton(
              onPressed: onAndroid
                  ? () {
                      setState(() => _enabled = !_enabled);
                      _listen();
                    }
                  : null,
              child: Text(_enabled ? 'Выключить компас' : 'Включить компас'),
            ),
            FilledButton.tonal(
              onPressed: _locating ? null : _locate,
              child: Text(_locating ? 'Определяем…' : 'Моя точка'),
            ),
            if (here != null && controller.radio.node?.e2ee == true)
              FilledButton.tonal(
                onPressed: _sendMine,
                child: const Text('Отправить мою точку'),
              ),
          ],
        ),
        if (!onAndroid)
          Text(
            'Компас работает в приложении на Android.',
            style: TextStyle(color: colors.onPrimaryContainer),
          ),
      ],
    );
  }

  String _course(double? heading) {
    if (heading == null) {
      return _enabled ? 'Ждём компас телефона…' : 'Вверху север';
    }
    final error = _compass.error;
    return [
      'Курс ${heading.round() % 360}° (${compassPoint(heading)})'
          '${error == null || error < 1 ? '' : ' ±${error.round()}°'}',
      if (!_compass.trueNorth) 'от магнитного севера',
      if (error != null && error > 25)
        'Неточно: покачайте телефон, как будто рисуете восьмёрку',
    ].join('\n');
  }
}

/// A rose that turns so that north on it is north outside. The arrow shows
/// [bearing]; without a [heading] north is at the top.
class CompassDial extends StatelessWidget {
  const CompassDial({
    super.key,
    required this.heading,
    required this.bearing,
    required this.ink,
    this.size = 204,
  });

  final double? heading;
  final double? bearing;
  final Color ink;
  final double size;

  @override
  Widget build(BuildContext context) => Semantics(
    image: true,
    label: [
      'Компас',
      if (heading != null) 'курс ${heading!.round() % 360}°',
      if (bearing != null) 'азимут цели ${bearing!.round() % 360}°',
    ].join(', '),
    child: SizedBox.square(
      dimension: size,
      child: CustomPaint(
        painter: _Dial(
          heading,
          bearing,
          ink,
          Theme.of(context).textTheme.labelLarge!,
        ),
      ),
    ),
  );
}

class _Dial extends CustomPainter {
  const _Dial(this.heading, this.bearing, this.ink, this.letters);

  final double? heading;
  final double? bearing;
  final Color ink;
  final TextStyle letters;

  @override
  void paint(Canvas canvas, Size size) {
    final radius = size.shortestSide / 2 - 2;
    final line = Paint()
      ..color = ink
      ..style = PaintingStyle.stroke
      ..strokeCap = StrokeCap.round;
    canvas
      ..translate(size.width / 2, size.height / 2)
      ..drawCircle(Offset.zero, radius, line..strokeWidth = 2);
    if (heading != null) {
      // The mark of the phone itself.
      canvas.drawPath(
        Path()
          ..moveTo(0, -radius + 9)
          ..lineTo(-7, -radius - 2)
          ..lineTo(7, -radius - 2)
          ..close(),
        Paint()..color = ink,
      );
    }
    void turned(double degrees, VoidCallback draw) {
      canvas
        ..save()
        ..rotate(degrees * pi / 180);
      draw();
      canvas.restore();
    }

    final north = -(heading ?? 0);
    for (var degrees = 0; degrees < 360; degrees += 15) {
      final long = degrees % 90 == 0;
      turned(north + degrees, () {
        canvas.drawLine(
          Offset(0, -radius + 10),
          Offset(0, -radius + (long ? 20 : 15)),
          line..strokeWidth = long ? 3 : 1.5,
        );
        if (!long) return;
        final letter = TextPainter(
          text: TextSpan(
            text: const ['С', 'В', 'Ю', 'З'][degrees ~/ 90],
            style: letters.copyWith(
              color: ink,
              fontSize: size.shortestSide / 11,
              fontWeight: degrees == 0 ? FontWeight.w900 : FontWeight.w500,
            ),
          ),
          textDirection: TextDirection.ltr,
        )..layout();
        letter.paint(canvas, Offset(-letter.width / 2, -radius + 22));
        letter.dispose();
      });
    }
    if (bearing case final bearing?) {
      turned(north + bearing, () {
        final tip = radius * .52;
        canvas.drawPath(
          Path()
            ..moveTo(0, -tip)
            ..lineTo(tip * .36, tip * .5)
            ..lineTo(0, tip * .22)
            ..lineTo(-tip * .36, tip * .5)
            ..close(),
          Paint()..color = ink,
        );
      });
    }
  }

  @override
  bool shouldRepaint(_Dial old) =>
      old.heading != heading || old.bearing != bearing || old.ink != ink;
}
