import 'dart:convert';
import 'dart:io';

import 'package:path_provider/path_provider.dart';

import 'app_settings.dart';
import 'settings_repository_contract.dart';

SettingsRepository createSettingsRepository() => _IoSettingsRepository();

class _IoSettingsRepository implements SettingsRepository {
  static const String _settingsFileName = 'settings-v1.json';
  AppSettings? _cache;

  Future<Directory> _supportDirectory() async {
    final directory = await getApplicationSupportDirectory();
    final appDirectory = Directory(
      '${directory.path}${Platform.pathSeparator}stealthmesh',
    );
    if (!await appDirectory.exists()) {
      await appDirectory.create(recursive: true);
    }
    return appDirectory;
  }

  @override
  Future<AppSettings> load() async {
    if (_cache != null) return _cache!;
    try {
      final directory = await _supportDirectory();
      final file = File(
        '${directory.path}${Platform.pathSeparator}$_settingsFileName',
      );
      if (!await file.exists()) return _cache = const AppSettings();
      final decoded = jsonDecode(await file.readAsString());
      return _cache = AppSettings.fromJson(decoded);
    } on Object {
      return _cache = const AppSettings();
    }
  }

  @override
  Future<void> save(AppSettings settings) async {
    final directory = await _supportDirectory();
    final file = File(
      '${directory.path}${Platform.pathSeparator}$_settingsFileName',
    );
    final temporary = File('${file.path}.tmp');
    await temporary.writeAsString(jsonEncode(settings.toJson()), flush: true);
    if (await file.exists()) await file.delete();
    await temporary.rename(file.path);
    _cache = settings;
  }

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) async {
    final directory = await _supportDirectory();
    final path =
        '${directory.path}${Platform.pathSeparator}'
        'wallpaper-${DateTime.now().microsecondsSinceEpoch}.jpg';
    final file = File(path);
    await file.writeAsBytes(bytes, flush: true);
    return path;
  }
}
