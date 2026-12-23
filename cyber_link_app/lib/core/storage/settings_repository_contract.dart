import 'app_settings.dart';

abstract interface class SettingsRepository {
  Future<AppSettings> load();
  Future<void> save(AppSettings settings);
  Future<String> saveWallpaperPhoto(List<int> bytes);
}

/// Test double; production uses [PersistentSettingsRepository].
class InMemorySettingsRepository implements SettingsRepository {
  AppSettings _settings = const AppSettings();

  @override
  Future<AppSettings> load() async => _settings;

  @override
  Future<void> save(AppSettings settings) async {
    _settings = settings;
  }

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) async =>
      'memory://wallpaper-${DateTime.now().microsecondsSinceEpoch}';
}
