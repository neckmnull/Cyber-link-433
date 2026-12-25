import '../../shared/models/user_profile.dart';
import 'local_store_io.dart'
    if (dart.library.js_interop) 'local_store_web.dart';

abstract interface class UserProfileRepository {
  Future<UserProfile> load();
  Future<void> save(UserProfile profile);
}

/// Kept on this phone only.
class PersistentUserProfileRepository implements UserProfileRepository {
  static const _name = 'user-profile-v1';

  @override
  Future<UserProfile> load() async {
    try {
      final json = await readJson(_name);
      return json == null ? UserProfile.demo() : UserProfile.fromJson(json);
    } on Object {
      return UserProfile.demo();
    }
  }

  @override
  Future<void> save(UserProfile profile) => writeJson(_name, profile.toJson());
}

/// Test double.
class InMemoryUserProfileRepository implements UserProfileRepository {
  UserProfile _profile = UserProfile.demo();

  @override
  Future<UserProfile> load() async => _profile;

  @override
  Future<void> save(UserProfile profile) async => _profile = profile;
}
