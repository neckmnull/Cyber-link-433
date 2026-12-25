import 'package:flutter/material.dart';

class WallpaperIcons extends CustomPainter {
  const WallpaperIcons({required this.preset, required this.ink});

  final String preset;
  final Color ink;

  @override
  void paint(Canvas canvas, Size size) {
    final icons = switch (preset) {
      'expressive-stars' => const [
        Icons.auto_awesome_rounded,
        Icons.nights_stay_rounded,
        Icons.star_rounded,
        Icons.public_rounded,
      ],
      'expressive-hike' => const [
        Icons.explore_rounded,
        Icons.terrain_rounded,
        Icons.flag_rounded,
        Icons.place_rounded,
      ],
      _ => const [
        Icons.radio_rounded,
        Icons.wifi_rounded,
        Icons.radar_rounded,
        Icons.bolt_rounded,
      ],
    };
    final glyphs = [
      for (final (index, icon) in icons.indexed)
        TextPainter(
          text: TextSpan(
            text: String.fromCharCode(icon.codePoint),
            style: TextStyle(
              color: ink.withValues(alpha: 0.67),
              fontFamily: icon.fontFamily,
              package: icon.fontPackage,
              fontSize: index.isEven ? 15 : 12,
            ),
          ),
          textDirection: TextDirection.ltr,
        )..layout(),
    ];

    canvas.save();
    canvas.clipRect(Offset.zero & size);
    for (var row = 0; row * 37 < size.height; row++) {
      final cy = 15.0 + row * 37;
      for (var col = 0; col * 44 < size.width; col++) {
        final cx = 15.0 + col * 44 + (row.isOdd ? 21 : 0);
        final glyph = glyphs[(row + 3 * col) % glyphs.length];
        final angle = (row + col).isEven ? -0.16 : 0.13;
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(angle);
        glyph.paint(canvas, Offset(-glyph.width / 2, -glyph.height / 2));
        canvas.restore();
      }
    }
    canvas.restore();

    for (final glyph in glyphs) {
      glyph.dispose();
    }
  }

  @override
  bool shouldRepaint(WallpaperIcons oldDelegate) =>
      oldDelegate.preset != preset || oldDelegate.ink != ink;
}
