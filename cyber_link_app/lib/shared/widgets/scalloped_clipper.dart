import 'dart:math' as math;

import 'package:flutter/material.dart';

/// Matching angular samples keep the center and orientation fixed during morphs.
List<Offset> radialContour(double Function(double angle) radius) =>
    List.generate(144, (i) {
      final angle = 2 * math.pi * i / 144;
      return Offset.fromDirection(angle, radius(angle));
    });

List<Offset> scallops(
  int lobes,
  double depth, {
  double phase = 0,
  double bias = 0,
}) => radialContour((angle) {
  final wave = (1 - math.cos((angle - phase) * lobes)) / 2;
  return 1 - depth * wave * (1 - bias + bias * wave);
});

Path contourPath(Size size, List<Offset> points) {
  final center = size.center(Offset.zero);
  Offset at(int i) =>
      center + points[i % points.length] * (size.shortestSide / 2);
  final path = Path()..moveTo(at(0).dx, at(0).dy);
  for (int i = 0; i < points.length; i++) {
    final a = at(i);
    final b = at(i + 1);
    final c = a + (b - at(i - 1)) / 6;
    final d = b - (at(i + 2) - a) / 6;
    path.cubicTo(c.dx, c.dy, d.dx, d.dy, b.dx, b.dy);
  }
  return path..close();
}

class ScallopedClipper extends CustomClipper<Path> {
  const ScallopedClipper({this.lobes = 12});
  final int lobes;
  static final _cache = <int, List<Offset>>{};
  List<Offset> get points => _cache.putIfAbsent(
    lobes,
    () => scallops(lobes, lobes == 6 ? .14 : .095, phase: -math.pi / 2),
  );

  @override
  Path getClip(Size size) => contourPath(size, points);

  @override
  bool shouldReclip(ScallopedClipper oldClipper) => oldClipper.lobes != lobes;
}
