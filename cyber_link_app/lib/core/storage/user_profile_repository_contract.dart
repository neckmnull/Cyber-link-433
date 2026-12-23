import '../../shared/models/user_profile.dart';

abstract interface class UserProfileRepository {
  Future<UserProfile> load();
  Future<void> save(UserProfile profile);
}

/// Test double; production uses [PersistentUserProfileRepository].
class InMemoryUserProfileRepository implements UserProfileRepository {
  UserProfile _profile = UserProfile.demo();

  @override
  Future<UserProfile> load() async => _profile;

  @override
  Future<void> save(UserProfile profile) async {
    _profile = profile;
  }
}
