import 'dart:ui' as ui;

import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/shared/widgets/wallpaper_background.dart';
import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  const cases = [
    ('expressive-radio', [0xFFCEE0D9, 0xFF779D90]),
    ('expressive-stars', [0xFFDED4EB, 0xFF9C87B7]),
    ('expressive-hike', [0xFF253743, 0xFF607D8F]),
  ];

  for (final (preset, colors) in cases) {
    testWidgets('$preset icons are visible on the wallpaper thumbnail', (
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
                    id: preset,
                    kind: WallpaperKind.expressive,
                    colors: colors,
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
      var maxDiff = 0;
      for (var i = 0; i < 112 * 80 * 4; i += 4) {
        final diff =
            (pixels!.getUint8(0) - pixels.getUint8(i)).abs() +
            (pixels.getUint8(1) - pixels.getUint8(i + 1)).abs() +
            (pixels.getUint8(2) - pixels.getUint8(i + 2)).abs();
        if (diff > maxDiff) maxDiff = diff;
      }
      expect(maxDiff, greaterThan(45));
    });
  }
}
