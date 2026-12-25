import 'package:flutter/material.dart';

Widget buildWallpaperImage(String path, Color fallback) => ColoredBox(
  color: fallback,
  child: const Center(child: Icon(Icons.image_not_supported_outlined)),
);
