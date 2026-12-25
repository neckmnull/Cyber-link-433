import 'dart:io';

import 'package:flutter/material.dart';

Widget buildWallpaperImage(String path, Color fallback) => Image.file(
  File(path),
  fit: BoxFit.cover,
  alignment: Alignment.center,
  errorBuilder: (context, error, stackTrace) => ColoredBox(
    color: fallback,
    child: const Center(child: Icon(Icons.image_not_supported_outlined)),
  ),
);
