import '../../shared/models/user_profile.dart';
import 'user_profile_repository_contract.dart';
import 'user_profile_repository_platform_stub.dart'
    if (dart.library.io) 'user_profile_repository_platform_io.dart'
    if (dart.library.html) 'user_profile_repository_platform_web.dart';

export 'user_profile_repository_contract.dart';

/// Picks the platform-appropriate private local store for user profiles.
/// Profiles are stored on the device only; they are never uploaded.
class PersistentUserProfileRepository implements UserProfileRepository {
  final UserProfileRepository _delegate;
  PersistentUserProfileRepository() : _delegate = createUserProfileRepository();

  @override
  Future<UserProfile> load() => _delegate.load();

  @override
  Future<void> save(UserProfile profile) => _delegate.save(profile);
}
