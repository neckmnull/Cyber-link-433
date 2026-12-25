import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:flutter/physics.dart';

import '../models/avatar_style.dart';
import 'scalloped_clipper.dart';

class Avatar extends StatelessWidget {
  const Avatar({
    super.key,
    required this.initials,
    this.style = const AvatarStyle(),
    this.size = 40,
    this.animateShape = false,
    this.group = false,
    this.swatch = false,
    this.icon,
    this.photo,
  });

  final String initials;
  final AvatarStyle style;
  final double size;
  final bool animateShape;
  final bool group;
  final bool swatch;
  final IconData? icon;

  /// Covers the letters as soon as it is there.
  final ImageProvider? photo;

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    final tint = style.tint.argb;
    final fill = tint == null ? colors.secondaryContainer : Color(tint);
    final ink = tint == null
        ? colors.onSecondaryContainer
        : fill.computeLuminance() > 0.179
        ? Colors.black
        : Colors.white;
    final letters = initials.toUpperCase().replaceAll(
      RegExp(r'[^\p{L}]', unicode: true),
      '',
    );
    final face = ColoredBox(
      color: fill,
      child: Center(
        child: icon != null
            ? Icon(icon, size: size * 0.5, color: ink)
            : Padding(
                padding: EdgeInsets.all(size * 0.14),
                child: FittedBox(
                  fit: BoxFit.scaleDown,
                  child: group || (letters.isEmpty && !swatch)
                      ? Icon(
                          group ? Icons.groups_rounded : Icons.person_rounded,
                          color: ink,
                          size: size * .62,
                        )
                      : Text(
                          letters,
                          maxLines: 1,
                          style: TextStyle(
                            color: ink,
                            fontSize: size * 0.37,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                ),
              ),
      ),
    );
    return Center(
      widthFactor: 1,
      heightFactor: 1,
      child: FittedBox(
        fit: BoxFit.scaleDown,
        child: SizedBox.square(
          dimension: size,
          child: clipAvatarFace(
            context,
            shape: style.shape,
            animateShape: animateShape,
            child: photo == null
                ? face
                : Image(
                    image: photo!,
                    fit: BoxFit.cover,
                    frameBuilder: (_, child, frame, loadedSynchronously) =>
                        loadedSynchronously || frame != null ? child : face,
                    errorBuilder: (_, _, _) => face,
                  ),
          ),
        ),
      ),
    );
  }
}

Widget clipAvatarFace(
  BuildContext context, {
  required AvatarShape shape,
  required Widget child,
  bool animateShape = false,
}) {
  if (animateShape && !MediaQuery.disableAnimationsOf(context)) {
    return TweenAnimationBuilder<List<Offset>>(
      duration: Durations.medium4,
      curve: _ShapeSpring(),
      tween: _ContourTween(end: _contour(shape)),
      builder: (context, points, child) =>
          ClipPath(clipper: _ContourClipper(points), child: child),
      child: child,
    );
  }
  return switch (shape) {
    AvatarShape.circle => ClipOval(child: child),
    AvatarShape.wave => ClipPath(
      clipper: const ScallopedClipper(lobes: 6),
      child: child,
    ),
    AvatarShape.flower => ClipPath(
      clipper: const ScallopedClipper(),
      child: child,
    ),
    _ => ClipPath(clipper: _ContourClipper(_contour(shape)), child: child),
  };
}

final _contours = <AvatarShape, List<Offset>>{};
List<Offset> _contour(AvatarShape shape) => _contours.putIfAbsent(
  shape,
  () => switch (shape) {
    AvatarShape.circle => radialContour((_) => 1),
    AvatarShape.wave => const ScallopedClipper(lobes: 6).points,
    AvatarShape.flower => const ScallopedClipper().points,
    AvatarShape.roundedSquare => _roundedBox(1, 1, .56),
    AvatarShape.pill => _roundedBox(1, .7, .7),
    AvatarShape.diamond => _roundedBox(.8, .8, .32, rotation: math.pi / 4),
    AvatarShape.clover => scallops(
      4,
      .24,
      phase: math.pi / 4,
      bias: .9,
    ).map((point) => point * 1.15).toList(),
    AvatarShape.petals => scallops(8, .22, bias: .8),
    AvatarShape.sunny => scallops(8, .16, bias: -.8),
  },
);

// Intersect each ray with the straight edge or the rounded corner.
List<Offset> _roundedBox(double w, double h, double r, {double rotation = 0}) =>
    radialContour((angle) {
      final x = math.cos(angle - rotation).abs();
      final y = math.sin(angle - rotation).abs();
      final edge = math.min(w / x, h / y);
      final a = w - r;
      final b = h - r;
      if (edge * x <= a || edge * y <= b) return edge;
      final cross = x * b - y * a;
      return a * x + b * y + math.sqrt(math.max(0, r * r - cross * cross));
    });

class _ShapeSpring extends Curve {
  static final _motion = SpringSimulation(
    SpringDescription.withDampingRatio(mass: 1, stiffness: 380, ratio: .8),
    0,
    1,
    0,
  );

  @override
  double transformInternal(double t) =>
      _motion.x(t * Durations.medium4.inMilliseconds / 1000);
}

class _ContourTween extends Tween<List<Offset>> {
  _ContourTween({required super.end});

  @override
  List<Offset> lerp(double t) =>
      List.generate(end!.length, (i) => Offset.lerp(begin![i], end![i], t)!);
}

class _ContourClipper extends CustomClipper<Path> {
  const _ContourClipper(this.points);
  final List<Offset> points;
  @override
  Path getClip(Size size) => contourPath(size, points);

  @override
  bool shouldReclip(_ContourClipper oldClipper) => oldClipper.points != points;
}
