import 'app_settings.dart';
import 'local_store_io.dart'
    if (dart.library.js_interop) 'local_store_web.dart';

abstract interface class SettingsRepository {
  Future<AppSettings> load();
  Future<void> save(AppSettings settings);
  Future<String> saveWallpaperPhoto(List<int> bytes);
}

/// Kept on this phone only.
class PersistentSettingsRepository implements SettingsRepository {
  static const _name = 'settings-v1';

  @override
  Future<AppSettings> load() async {
    try {
      final json = await readJson(_name);
      return json == null ? const AppSettings() : AppSettings.fromJson(json);
    } on Object {
      return const AppSettings();
    }
  }

  @override
  Future<void> save(AppSettings settings) =>
      writeJson(_name, settings.toJson());

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) => savePhoto(bytes);
}

/// Test double.
class InMemorySettingsRepository implements SettingsRepository {
  AppSettings _settings = const AppSettings();

  @override
  Future<AppSettings> load() async => _settings;

  @override
  Future<void> save(AppSettings settings) async => _settings = settings;

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) async =>
      'memory://wallpaper-${DateTime.now().microsecondsSinceEpoch}';
}
