import 'dart:ui' as ui;

import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/shared/widgets/wallpaper_background.dart';
import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  const cases = [
    ('dots', 0xFFE8DCF6, Offset(12, 12)),
    ('geometry', 0xFFDCEEFF, Offset(16, 10)),
    ('waves', 0xFFFFE7D2, Offset(28, 14)),
  ];

  for (final (pattern, background, sample) in cases) {
    testWidgets('$pattern is visible on the wallpaper thumbnail', (
      tester,
    ) async {
      final key = GlobalKey();
      await tester.pumpWidget(
        MaterialApp(
          home: Center(
            child: RepaintBoundary(
              key: key,
              child: SizedBox(
                width: 112,
                height: 80,
                child: WallpaperBackground(
                  wallpaper: ChatWallpaper(
                    id: pattern,
                    kind: WallpaperKind.pattern,
                    colors: [background],
                    pattern: pattern,
                  ),
                  child: const SizedBox.shrink(),
                ),
              ),
            ),
          ),
        ),
      );

      final pixels = await tester.runAsync(() async {
        final boundary =
            key.currentContext!.findRenderObject()! as RenderRepaintBoundary;
        final image = boundary.toImageSync();
        try {
          return await image.toByteData(format: ui.ImageByteFormat.rawRgba);
        } finally {
          image.dispose();
        }
      });
      expect(pixels, isNotNull);
      final offset = (sample.dy.toInt() * 112 + sample.dx.toInt()) * 4;
      final contrast = [
        for (var channel = 0; channel < 3; channel++)
          (pixels!.getUint8(channel) - pixels.getUint8(offset + channel)).abs(),
      ].reduce((a, b) => a + b);
      expect(contrast, greaterThan(60));
    });
  }
}
