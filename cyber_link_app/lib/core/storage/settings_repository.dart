import 'app_settings.dart';
import 'settings_repository_contract.dart';
import 'settings_repository_platform_stub.dart'
    if (dart.library.io) 'settings_repository_platform_io.dart'
    if (dart.library.html) 'settings_repository_platform_web.dart'
    as platform;

export 'settings_repository_contract.dart';

/// Picks the platform-appropriate private local store. Android/iOS uses the
/// app support directory; web preview uses browser local storage. Neither path
/// syncs preferences or wallpaper images to the device or a server.
class PersistentSettingsRepository implements SettingsRepository {
  PersistentSettingsRepository()
    : _delegate = platform.createSettingsRepository();

  final SettingsRepository _delegate;

  @override
  Future<AppSettings> load() => _delegate.load();

  @override
  Future<void> save(AppSettings settings) => _delegate.save(settings);

  @override
  Future<String> saveWallpaperPhoto(List<int> bytes) =>
      _delegate.saveWallpaperPhoto(bytes);
}
