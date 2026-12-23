import 'package:flutter/material.dart';

import '../../core/storage/app_settings.dart';
import 'wallpaper_image.dart';

class WallpaperBackground extends StatelessWidget {
  const WallpaperBackground({
    super.key,
    required this.wallpaper,
    required this.child,
  });

  final ChatWallpaper wallpaper;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = wallpaper.colors.map(Color.new).toList();
    final first = colors.isEmpty || wallpaper.isDefault
        ? Theme.of(context).colorScheme.surface
        : colors.first;
    final decoration = switch (wallpaper.kind) {
      WallpaperKind.solid ||
      WallpaperKind.pattern => BoxDecoration(color: first),
      WallpaperKind.gradient => BoxDecoration(
        gradient: LinearGradient(
          begin: Alignment.topLeft,
          end: Alignment.bottomRight,
          colors: colors.length > 1 ? colors : <Color>[first, first],
        ),
      ),
      WallpaperKind.photo => const BoxDecoration(color: Colors.black),
    };

    return Stack(
      fit: StackFit.expand,
      children: [
        DecoratedBox(decoration: decoration),
        if (wallpaper.kind == WallpaperKind.photo &&
            wallpaper.photoPath != null)
          buildWallpaperImage(wallpaper.photoPath!, first),
        if (wallpaper.kind == WallpaperKind.pattern)
          CustomPaint(
            painter: _WallpaperPatternPainter(wallpaper.pattern, first),
          ),
        if (wallpaper.kind == WallpaperKind.photo)
          ColoredBox(color: Colors.black.withValues(alpha: 0.16)),
        if (wallpaper.kind == WallpaperKind.gradient ||
            wallpaper.kind == WallpaperKind.pattern)
          ColoredBox(
            color: Theme.of(context).colorScheme.surface
                .withValues(alpha: 0.12),
          ),
        child,
      ],
    );
  }
}

class _WallpaperPatternPainter extends CustomPainter {
  const _WallpaperPatternPainter(this.pattern, this.background);

  final String pattern;
  final Color background;

  @override
  void paint(Canvas canvas, Size size) {
    final contrast = background.computeLuminance() > 0.4
        ? Colors.black
        : Colors.white;
    final ink = Color.lerp(background, contrast, 0.29)!;
    final paint = Paint()
      ..color = ink
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1.6;

    if (pattern == 'dots') {
      final fill = Paint()..color = ink;
      for (double y = 12; y < size.height; y += 24) {
        final row = (y / 24).floor();
        for (double x = row.isEven ? 12 : 0; x < size.width; x += 24) {
          canvas.drawCircle(Offset(x, y), 2.2, fill);
        }
      }
      return;
    }
    if (pattern == 'geometry') {
      for (double y = 16; y < size.height; y += 32) {
        for (double x = 16; x < size.width; x += 32) {
          canvas.drawRRect(
            RRect.fromRectAndRadius(
              Rect.fromCenter(center: Offset(x, y), width: 12, height: 12),
              const Radius.circular(3),
            ),
            paint,
          );
        }
      }
      return;
    }

    final path = Path();
    for (double y = 14; y < size.height + 8; y += 24) {
      path.moveTo(0, y);
      for (double x = 0; x < size.width; x += 56) {
        path.quadraticBezierTo(x + 14, y - 12, x + 28, y);
        path.quadraticBezierTo(x + 42, y + 12, x + 56, y);
      }
    }
    canvas.save();
    canvas.clipRect(Offset.zero & size);
    canvas.drawPath(path, paint);
    canvas.restore();
  }

  @override
  bool shouldRepaint(_WallpaperPatternPainter oldDelegate) =>
      oldDelegate.pattern != pattern || oldDelegate.background != background;
}
