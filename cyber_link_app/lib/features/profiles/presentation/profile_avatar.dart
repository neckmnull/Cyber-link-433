import 'package:flutter/material.dart';

import '../../../shared/models/avatar_style.dart';
import '../../../shared/widgets/avatar.dart';
import 'profile_image_io.dart'
    if (dart.library.js_interop) 'profile_image_web.dart';

/// Displays an avatar with an optional local photo and styled shape/tint fallback.
class ProfileAvatar extends StatelessWidget {
  const ProfileAvatar({
    super.key,
    required this.initials,
    this.imagePath,
    this.style = const AvatarStyle(),
    this.size = 96,
  });

  final String initials;
  final String? imagePath;
  final AvatarStyle style;
  final double size;

  @override
  Widget build(BuildContext context) {
    final path = imagePath;
    return Avatar(
      initials: initials,
      style: style,
      size: size,
      photo: path == null || path.isEmpty ? null : profileImageProvider(path),
    );
  }
}
