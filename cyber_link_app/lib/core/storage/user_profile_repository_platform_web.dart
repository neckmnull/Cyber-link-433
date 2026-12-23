import 'dart:convert';

import 'package:web/web.dart' as web;

import '../../shared/models/user_profile.dart';
import 'user_profile_repository_contract.dart';

UserProfileRepository createUserProfileRepository() =>
    _WebUserProfileRepository();

class _WebUserProfileRepository implements UserProfileRepository {
  static const String _profileKey = 'stealthmesh.userProfile.v1';
  UserProfile? _cache;

  @override
  Future<UserProfile> load() async {
    if (_cache != null) return _cache!;
    try {
      final value = web.window.localStorage.getItem(_profileKey);
      if (value == null) return _cache = UserProfile.demo();
      return _cache = UserProfile.fromJson(jsonDecode(value));
    } on Object {
      return _cache = UserProfile.demo();
    }
  }

  @override
  Future<void> save(UserProfile profile) async {
    web.window.localStorage.setItem(_profileKey, jsonEncode(profile.toJson()));
    _cache = profile;
  }
}
