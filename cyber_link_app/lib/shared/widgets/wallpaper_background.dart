import 'package:flutter/material.dart';

import '../../core/storage/app_settings.dart';
import 'wallpaper_icons.dart';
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
      WallpaperKind.expressive => BoxDecoration(color: first),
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
      fit: StackFit.passthrough,
      children: [
        Positioned.fill(child: DecoratedBox(decoration: decoration)),
        if (wallpaper.kind == WallpaperKind.expressive)
          Positioned.fill(
            child: CustomPaint(
              painter: WallpaperIcons(
                preset: wallpaper.id,
                ink: colors.length > 1
                    ? colors[1]
                    : Theme.of(context).colorScheme.outline,
              ),
            ),
          ),
        if (wallpaper.kind == WallpaperKind.photo &&
            wallpaper.photoPath != null)
          Positioned.fill(
            child: buildWallpaperImage(wallpaper.photoPath!, first),
          ),
        if (wallpaper.kind == WallpaperKind.photo)
          Positioned.fill(
            child: ColoredBox(color: Colors.black.withValues(alpha: 0.16)),
          ),
        if (wallpaper.kind == WallpaperKind.gradient)
          Positioned.fill(
            child: ColoredBox(
              color: Theme.of(context).colorScheme.surface
                  .withValues(alpha: 0.12),
            ),
          ),
        child,
      ],
    );
  }
}
