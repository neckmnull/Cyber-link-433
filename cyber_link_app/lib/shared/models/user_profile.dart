/// Local user profile. Profiles are stored on the device only; there is no
/// profile synchronization with another device or backend.
enum ProfileVisibility { contacts, shared, hidden }

extension ProfileVisibilityX on ProfileVisibility {
  String get label => switch (this) {
    ProfileVisibility.contacts => 'Только контакты',
    ProfileVisibility.shared => 'Доступно тем, кому я поделился профилем',
    ProfileVisibility.hidden => 'Скрытый профиль',
  };
}

/// Maximum length of the biography. Bios support multiline text.
const int kMaxBioLength = 200;

String _truncateBio(String bio) =>
    bio.length > kMaxBioLength ? bio.substring(0, kMaxBioLength) : bio;

/// A local user profile: nickname, optional username, biography, optional
/// avatar file path, public StealthMesh ID and visibility.
class UserProfile {
  UserProfile({
    required this.id,
    required this.nickname,
    this.username,
    String? bio,
    this.avatarPath,
    required this.publicId,
    this.visibility = ProfileVisibility.contacts,
    DateTime? updatedAt,
  }) : bio = _truncateBio(bio ?? ''),
       updatedAt = updatedAt ?? DateTime.now();

  /// Default profile used when nothing has been stored yet.
  factory UserProfile.demo() => UserProfile(
    id: 'local',
    nickname: 'Вы',
    bio: 'Локальный профиль Cyber-Link.',
    publicId: 'SM-LOCAL',
  );

  factory UserProfile.fromJson(Object? source) {
    if (source is! Map) return UserProfile.demo();
    final map = Map<String, Object?>.from(source);
    final bio = map['bio'] is String ? map['bio']! as String : '';
    final visibility = switch (map['visibility']) {
      'shared' => ProfileVisibility.shared,
      'hidden' => ProfileVisibility.hidden,
      _ => ProfileVisibility.contacts,
    };
    return UserProfile(
      id: map['id'] is String ? map['id']! as String : 'local',
      nickname: map['nickname'] is String ? map['nickname']! as String : 'Вы',
      username: map['username'] is String ? map['username']! as String : null,
      bio: _truncateBio(bio),
      avatarPath: map['avatarPath'] is String
          ? map['avatarPath']! as String
          : null,
      publicId: map['publicId'] is String
          ? map['publicId']! as String
          : 'SM-LOCAL',
      visibility: visibility,
    );
  }

  final String id;
  final String nickname;
  final String? username;
  final String bio;
  final String? avatarPath;
  final String publicId;
  final ProfileVisibility visibility;

  /// Last update time; set when the profile is created.
  final DateTime updatedAt;

  String get initials {
    final parts = nickname.trim().split(RegExp(r'\s+'));
    if (parts.isEmpty || parts.first.isEmpty) return '?';
    return parts
        .take(2)
        .map((part) => part.isEmpty ? '?' : part.substring(0, 1))
        .join();
  }

  bool get hasAvatar => avatarPath != null && avatarPath!.isNotEmpty;

  UserProfile copyWith({
    String? id,
    String? nickname,
    String? username,
    String? bio,
    String? avatarPath,
    bool clearAvatar = false,
    String? publicId,
    ProfileVisibility? visibility,
    DateTime? updatedAt,
  }) {
    return UserProfile(
      id: id ?? this.id,
      nickname: nickname ?? this.nickname,
      username: username ?? this.username,
      bio: bio != null ? _truncateBio(bio) : this.bio,
      avatarPath: clearAvatar ? null : (avatarPath ?? this.avatarPath),
      publicId: publicId ?? this.publicId,
      visibility: visibility ?? this.visibility,
      updatedAt: updatedAt ?? this.updatedAt,
    );
  }

  Map<String, Object?> toJson() => <String, Object?>{
    'id': id,
    'nickname': nickname,
    'username': username,
    'bio': bio,
    'avatarPath': avatarPath,
    'publicId': publicId,
    'visibility': visibility.name,
  };
}
