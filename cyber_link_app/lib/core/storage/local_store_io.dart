import 'dart:convert';
import 'dart:io';

import 'package:path_provider/path_provider.dart';

/// Small private files in the folder of the app. Nothing here leaves the phone.
Future<File> _file(String name) async {
  final support = await getApplicationSupportDirectory();
  final folder = await Directory(
    '${support.path}${Platform.pathSeparator}stealthmesh',
  ).create(recursive: true);
  return File('${folder.path}${Platform.pathSeparator}$name');
}

/// Null if there is no such file yet.
Future<Object?> readJson(String name) async {
  final file = await _file('$name.json');
  return await file.exists() ? jsonDecode(await file.readAsString()) : null;
}

/// The old file stays whole until the new one is complete: renaming replaces it
/// in one step, whenever the phone stops the app.
Future<void> writeJson(String name, Object json) async {
  final file = await _file('$name.json');
  final fresh = await File('${file.path}.tmp')
      .writeAsString(jsonEncode(json), flush: true);
  await fresh.rename(file.path);
}

/// Returns the path for the picture widget.
Future<String> savePhoto(List<int> bytes) async {
  final file = await _file(
    'wallpaper-${DateTime.now().microsecondsSinceEpoch}.jpg',
  );
  await file.writeAsBytes(bytes, flush: true);
  return file.path;
}
