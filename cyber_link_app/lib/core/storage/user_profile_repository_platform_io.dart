import 'dart:convert';
import 'dart:io';

import 'package:path_provider/path_provider.dart';

import '../../shared/models/user_profile.dart';
import 'user_profile_repository_contract.dart';

UserProfileRepository createUserProfileRepository() =>
    _IoUserProfileRepository();

class _IoUserProfileRepository implements UserProfileRepository {
  static const String _profileFileName = 'user-profile-v1.json';
  UserProfile? _cache;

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
  Future<UserProfile> load() async {
    if (_cache != null) return _cache!;
    try {
      final directory = await _supportDirectory();
      final file = File(
        '${directory.path}${Platform.pathSeparator}$_profileFileName',
      );
      if (!await file.exists()) return _cache = UserProfile.demo();
      final decoded = jsonDecode(await file.readAsString());
      return _cache = UserProfile.fromJson(decoded);
    } on Object {
      return _cache = UserProfile.demo();
    }
  }

  @override
  Future<void> save(UserProfile profile) async {
    final directory = await _supportDirectory();
    final file = File(
      '${directory.path}${Platform.pathSeparator}$_profileFileName',
    );
    final temporary = File('${file.path}.tmp');
    await temporary.writeAsString(jsonEncode(profile.toJson()), flush: true);
    if (await file.exists()) await file.delete();
    await temporary.rename(file.path);
    _cache = profile;
  }
}
