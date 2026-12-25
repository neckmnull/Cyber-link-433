import 'dart:convert';

import 'package:web/web.dart' as web;

/// The preview in a browser keeps the same things in its local storage.
Future<Object?> readJson(String name) async {
  final value = web.window.localStorage.getItem('stealthmesh.$name');
  return value == null ? null : jsonDecode(value);
}

Future<void> writeJson(String name, Object json) async =>
    web.window.localStorage.setItem('stealthmesh.$name', jsonEncode(json));

Future<String> savePhoto(List<int> bytes) async {
  final key = 'stealthmesh.wallpaper.${DateTime.now().microsecondsSinceEpoch}';
  web.window.localStorage.setItem(key, base64Encode(bytes));
  return 'web-photo:$key';
}
