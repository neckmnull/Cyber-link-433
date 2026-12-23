import 'package:flutter/material.dart';

import 'profile_image_io.dart'
    if (dart.library.js_interop) 'profile_image_web.dart';

/// Displays a circular avatar with initials as the loading and error fallback.
class ProfileAvatar extends StatelessWidget {
  const ProfileAvatar({
    super.key,
    required this.initials,
    this.imagePath,
    this.size = 96,
  });

  final String initials;
  final String? imagePath;
  final double size;

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    final fallback = ColoredBox(
      color: colors.secondaryContainer,
      child: Center(
        child: Text(
          initials,
          style: TextStyle(
            fontSize: size * 0.4,
            fontWeight: FontWeight.w700,
            color: colors.onSecondaryContainer,
          ),
        ),
      ),
    );
    final path = imagePath;

    return Center(
      widthFactor: 1,
      heightFactor: 1,
      child: FittedBox(
        fit: BoxFit.scaleDown,
        child: SizedBox.square(
          dimension: size,
          child: ClipOval(
            child: path == null || path.isEmpty
                ? fallback
                : Image(
                    image: profileImageProvider(path),
                    fit: BoxFit.cover,
                    frameBuilder:
                        (context, child, frame, loadedSynchronously) =>
                            loadedSynchronously || frame != null
                            ? child
                            : fallback,
                    errorBuilder: (context, error, stackTrace) => fallback,
                  ),
          ),
        ),
      ),
    );
  }
}
