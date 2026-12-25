import 'dart:convert';

import 'package:web/web.dart' as web;

import 'package:flutter/material.dart';

Widget buildWallpaperImage(String path, Color fallback) {
  final key = path.startsWith('web-photo:')
      ? path.substring('web-photo:'.length)
      : null;
  final encoded = key == null ? null : web.window.localStorage.getItem(key);
  if (encoded == null) {
    return ColoredBox(
      color: fallback,
      child: const Center(child: Icon(Icons.image_not_supported_outlined)),
    );
  }
  try {
    return Image.memory(
      base64Decode(encoded),
      fit: BoxFit.cover,
      alignment: Alignment.center,
      errorBuilder: (context, error, stackTrace) => ColoredBox(
        color: fallback,
        child: const Center(child: Icon(Icons.image_not_supported_outlined)),
      ),
    );
  } on FormatException {
    return ColoredBox(
      color: fallback,
      child: const Center(child: Icon(Icons.image_not_supported_outlined)),
    );
  }
}
