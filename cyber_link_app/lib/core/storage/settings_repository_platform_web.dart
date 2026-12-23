import 'dart:convert';

import 'package:web/web.dart' as web;

import 'app_settings.dart';
import 'settings_repository_contract.dart';

SettingsRepository createSettingsRepository() => _WebSettingsRepository();

class _WebSettingsRepository implements SettingsRepository {
  static const String _settingsKey = 'stealthmesh.settings.v1';
  static const String _photoPrefix = 'stealthmesh.wallpaper.';
  AppSettings? _cache;

  @override
  Future<AppSettings> load() async {
    if (_cache != null) return _cache!;
    try {
      final value = web.window.localStorage.getItem(_settingsKey);
      if (value == null) return _cache = const AppSettings();
      return _cache = AppSettings.fromJson(jsonDecode(value));
    } on Object {
      return _cache = const AppSettings();
    }
  }

  @override
  Future<void> save(AppSettings settings) async {
    web.window.localStorage.setItem(
      _settingsKey,
      jsonEncode(settings.toJson()),
    );
    _cache = settings;
  }

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) async {
    final key = '$_photoPrefix${DateTime.now().microsecondsSinceEpoch}';
    web.window.localStorage.setItem(key, base64Encode(bytes));
    return 'web-photo:$key';
  }
}
