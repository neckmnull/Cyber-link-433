import '../../shared/models/avatar_style.dart';

enum AppThemeMode { system, light, dark }

enum ListDensity { comfortable, compact }

enum AutoLock { immediately, seconds30, minute1, minutes5, manual }

enum AppFontFamily { robotoFlex, manrope, lora }

enum AppPalette { ocean, blackWhite, sirius, violet, forest, nightVision }

/// Accent option for the Black & White palette. The orange value is the
/// vivid accent color shared by the app icon reference.
enum AppBlackWhiteAccent { none, orange, yellow, red, emerald, darkPurple }

const int kBlackWhiteAccentOrange = 0xFFFD6A01;

enum WallpaperKind { solid, gradient, expressive, photo }

extension AppThemeModeX on AppThemeMode {
  String get label => switch (this) {
    AppThemeMode.system => 'Системная',
    AppThemeMode.light => 'Светлая',
    AppThemeMode.dark => 'Тёмная',
  };
}

extension ListDensityX on ListDensity {
  String get label => switch (this) {
    ListDensity.comfortable => 'Обычная',
    ListDensity.compact => 'Компактная',
  };
}

extension AutoLockX on AutoLock {
  String get label => switch (this) {
    AutoLock.immediately => 'Сразу при выходе из приложения',
    AutoLock.seconds30 => 'Через 30 секунд',
    AutoLock.minute1 => 'Через 1 минуту',
    AutoLock.minutes5 => 'Через 5 минут',
    AutoLock.manual => 'Вручную',
  };

  Duration? get duration => switch (this) {
    AutoLock.immediately => Duration.zero,
    AutoLock.seconds30 => const Duration(seconds: 30),
    AutoLock.minute1 => const Duration(minutes: 1),
    AutoLock.minutes5 => const Duration(minutes: 5),
    AutoLock.manual => null,
  };
}

extension AppFontFamilyX on AppFontFamily {
  String get label => switch (this) {
    AppFontFamily.robotoFlex => 'Современный',
    AppFontFamily.manrope => 'Тонкий',
    AppFontFamily.lora => 'С засечками',
  };

  String get familyName => switch (this) {
    AppFontFamily.robotoFlex => 'RobotoFlexVariable',
    AppFontFamily.manrope => 'Manrope',
    AppFontFamily.lora => 'Lora',
  };

  String get fontName => switch (this) {
    AppFontFamily.robotoFlex => 'Roboto Flex',
    AppFontFamily.manrope => 'Manrope Light',
    AppFontFamily.lora => 'Lora',
  };
}

extension AppPaletteX on AppPalette {
  String get label => switch (this) {
    AppPalette.ocean => 'Океан',
    AppPalette.blackWhite => 'Чёрный и белый',
    AppPalette.sirius => 'Сириус Циан',
    AppPalette.violet => 'Material Violet',
    AppPalette.forest => 'Полевой лес',
    AppPalette.nightVision => 'Ночной ПНВ',
  };
}

extension AppBlackWhiteAccentX on AppBlackWhiteAccent {
  String get label => switch (this) {
    AppBlackWhiteAccent.none => 'Без акцента',
    AppBlackWhiteAccent.orange => 'Оранжевый акцент',
    AppBlackWhiteAccent.yellow => 'Жёлтый',
    AppBlackWhiteAccent.red => 'Красный',
    AppBlackWhiteAccent.emerald => 'Изумрудный',
    AppBlackWhiteAccent.darkPurple => 'Тёмно-фиолетовый',
  };

  int? get hex => switch (this) {
    AppBlackWhiteAccent.none => null,
    AppBlackWhiteAccent.orange => kBlackWhiteAccentOrange,
    AppBlackWhiteAccent.yellow => 0xFFE3D473,
    AppBlackWhiteAccent.red => 0xFFD72E2E,
    AppBlackWhiteAccent.emerald => 0xFF0E5047,
    AppBlackWhiteAccent.darkPurple => 0xFF22153C,
  };
}

/// A local chat wallpaper descriptor. Photo paths point only to a private
/// application support directory; wallpapers are never uploaded.
class ChatWallpaper {
  const ChatWallpaper({
    required this.id,
    required this.kind,
    this.colors = const <int>[0xFFF3E8FF],
    this.photoPath,
  });

  const ChatWallpaper.defaultWallpaper()
    : id = 'default',
      kind = WallpaperKind.solid,
      colors = const <int>[0xFFF3E8FF],
      photoPath = null;

  final String id;
  final WallpaperKind kind;
  final List<int> colors;
  final String? photoPath;

  bool get isDefault => id == 'default';

  Map<String, Object?> toJson() => <String, Object?>{
    'id': id,
    'kind': kind.name,
    'colors': colors,
    'photoPath': photoPath,
  };

  factory ChatWallpaper.fromJson(Object? source) {
    if (source is! Map) return const ChatWallpaper.defaultWallpaper();
    final map = Map<String, Object?>.from(source);
    // Older pattern wallpapers retain their base color as a solid wallpaper.
    final kind = WallpaperKind.values.firstWhere(
      (value) => value.name == map['kind'],
      orElse: () => WallpaperKind.solid,
    );
    final colors = map['colors'] is List
        ? (map['colors'] as List)
              .whereType<num>()
              .map((v) => v.toInt())
              .toList()
        : const <int>[0xFFF3E8FF];
    return ChatWallpaper(
      id: map['id'] is String ? map['id']! as String : 'default',
      kind: kind,
      colors: colors.isEmpty ? const <int>[0xFFF3E8FF] : colors,
      photoPath: map['photoPath'] is String
          ? map['photoPath']! as String
          : null,
    );
  }
}

class AppSettings {
  const AppSettings({
    this.themeMode = AppThemeMode.system,
    this.palette = AppPalette.ocean,
    this.textScale = 1.0,
    this.density = ListDensity.comfortable,
    this.fontFamily = AppFontFamily.robotoFlex,
    this.blackWhiteAccent = AppBlackWhiteAccent.none,
    this.largeTargets = false,
    this.notifications = false,
    this.autoLock = AutoLock.minute1,
    this.highContrast = false,
    this.pureBlackDark = false,
    this.reducedMotion = false,
    this.advanced = false,
    this.groupOnTop = false,
    this.defaultWallpaper = const ChatWallpaper.defaultWallpaper(),
    this.conversationWallpapers = const <String, ChatWallpaper>{},
    this.avatarStyles = const <String, AvatarStyle>{},
    this.recentEmojis = const <String>[],
    this.peerName = nobody,
    this.verifiedKey,
  });

  final AppThemeMode themeMode;
  final AppPalette palette;
  final double textScale;
  final ListDensity density;
  final AppFontFamily fontFamily;
  final AppBlackWhiteAccent blackWhiteAccent;
  final bool largeTargets;
  final bool notifications;
  final AutoLock autoLock;
  final bool highContrast;
  final bool pureBlackDark;
  final bool reducedMotion;

  /// Shows the laboratory of the radio, the terrain and the signal search.
  final bool advanced;

  /// The group is pinned above the talk with the friend.
  final bool groupOnTop;
  final ChatWallpaper defaultWallpaper;
  final Map<String, ChatWallpaper> conversationWallpapers;
  final Map<String, AvatarStyle> avatarStyles;
  final List<String> recentEmojis;

  /// Local name of the person holding the paired radio; never sent on air.
  /// Set by the owner of the phone; [nobody]: the nick of the friend is shown.
  final String peerName;
  static const nobody = 'Собеседник';

  /// Fingerprint of the radio key confirmed on this phone. Not a secret.
  final String? verifiedKey;

  AvatarStyle profileAvatar() => avatarStyles['profile'] ?? const AvatarStyle();

  AvatarStyle peerAvatar() =>
      avatarStyles['contact:peer'] ?? const AvatarStyle();

  ChatWallpaper wallpaperFor(String conversationId) =>
      conversationWallpapers[conversationId] ?? defaultWallpaper;

  Map<String, Object?> toJson() => <String, Object?>{
    'themeMode': themeMode.name,
    'palette': palette.name,
    'textScale': textScale,
    'density': density.name,
    'fontFamily': fontFamily.name,
    'blackWhiteAccent': blackWhiteAccent.name,
    'largeTargets': largeTargets,
    'notifications': notifications,
    'autoLock': autoLock.name,
    'highContrast': highContrast,
    'pureBlackDark': pureBlackDark,
    'reducedMotion': reducedMotion,
    'advancedSettings': advanced,
    'groupOnTop': groupOnTop,
    'defaultWallpaper': defaultWallpaper.toJson(),
    'conversationWallpapers': conversationWallpapers.map(
      (key, value) => MapEntry<String, Object?>(key, value.toJson()),
    ),
    'avatarStyles': avatarStyles.map(
      (key, style) => MapEntry(key, style.toJson()),
    ),
    'recentEmojis': recentEmojis,
    'peerName': peerName,
    'verifiedKey': verifiedKey,
  };

  factory AppSettings.fromJson(Object? source) {
    if (source is! Map) return const AppSettings();
    final map = Map<String, Object?>.from(source);
    T enumValue<T extends Enum>(List<T> values, Object? raw, T fallback) =>
        values.firstWhere((value) => value.name == raw, orElse: () => fallback);
    final rawWallpapers = map['conversationWallpapers'];
    final wallpapers = <String, ChatWallpaper>{};
    if (rawWallpapers is Map) {
      for (final entry in rawWallpapers.entries) {
        if (entry.key is String) {
          wallpapers[entry.key! as String] = ChatWallpaper.fromJson(
            entry.value,
          );
        }
      }
    }
    final rawAvatars = map['avatarStyles'];
    final scale = map['textScale'];
    final storedPalette = map['palette'];
    return AppSettings(
      themeMode: enumValue(
        AppThemeMode.values,
        map['themeMode'],
        AppThemeMode.system,
      ),
      palette: switch (storedPalette) {
        'materialYou' => AppPalette.sirius,
        'monoOrange' => AppPalette.blackWhite,
        _ => enumValue(AppPalette.values, storedPalette, AppPalette.ocean),
      },
      textScale: scale is num ? scale.toDouble().clamp(0.8, 1.6) : 1.0,
      density: enumValue(
        ListDensity.values,
        map['density'],
        ListDensity.comfortable,
      ),
      fontFamily: enumValue(
        AppFontFamily.values,
        map['fontFamily'],
        AppFontFamily.robotoFlex,
      ),
      blackWhiteAccent: storedPalette == 'monoOrange'
          ? AppBlackWhiteAccent.orange
          : enumValue(
              AppBlackWhiteAccent.values,
              map['blackWhiteAccent'],
              AppBlackWhiteAccent.none,
            ),
      largeTargets: map['largeTargets'] is bool
          ? map['largeTargets']! as bool
          : false,
      notifications: map['notifications'] == true,
      autoLock: enumValue(AutoLock.values, map['autoLock'], AutoLock.minute1),
      highContrast: map['highContrast'] is bool
          ? map['highContrast']! as bool
          : false,
      pureBlackDark: map['pureBlackDark'] == true,
      reducedMotion: map['reducedMotion'] == true,
      advanced: map['advancedSettings'] == true,
      groupOnTop: map['groupOnTop'] == true,
      defaultWallpaper: ChatWallpaper.fromJson(map['defaultWallpaper']),
      conversationWallpapers: wallpapers,
      avatarStyles: rawAvatars is Map
          ? Map.unmodifiable({
              for (final entry in rawAvatars.entries)
                if (entry.key is String)
                  entry.key as String: AvatarStyle.fromJson(entry.value),
            })
          : const <String, AvatarStyle>{},
      recentEmojis: map['recentEmojis'] is List
          ? (map['recentEmojis'] as List).whereType<String>().take(24).toList()
          : const <String>[],
      peerName: map['peerName'] is String
          ? map['peerName']! as String
          : 'Собеседник',
      verifiedKey: map['verifiedKey'] is String
          ? map['verifiedKey']! as String
          : null,
    );
  }

  AppSettings copyWith({
    AppThemeMode? themeMode,
    AppPalette? palette,
    double? textScale,
    ListDensity? density,
    AppFontFamily? fontFamily,
    AppBlackWhiteAccent? blackWhiteAccent,
    bool? largeTargets,
    bool? notifications,
    AutoLock? autoLock,
    bool? highContrast,
    bool? pureBlackDark,
    bool? reducedMotion,
    bool? advanced,
    bool? groupOnTop,
    ChatWallpaper? defaultWallpaper,
    Map<String, ChatWallpaper>? conversationWallpapers,
    Map<String, AvatarStyle>? avatarStyles,
    List<String>? recentEmojis,
    String? peerName,
    String? Function()? verifiedKey,
  }) {
    return AppSettings(
      themeMode: themeMode ?? this.themeMode,
      palette: palette ?? this.palette,
      textScale: textScale ?? this.textScale,
      density: density ?? this.density,
      fontFamily: fontFamily ?? this.fontFamily,
      blackWhiteAccent: blackWhiteAccent ?? this.blackWhiteAccent,
      largeTargets: largeTargets ?? this.largeTargets,
      notifications: notifications ?? this.notifications,
      autoLock: autoLock ?? this.autoLock,
      highContrast: highContrast ?? this.highContrast,
      pureBlackDark: pureBlackDark ?? this.pureBlackDark,
      reducedMotion: reducedMotion ?? this.reducedMotion,
      advanced: advanced ?? this.advanced,
      groupOnTop: groupOnTop ?? this.groupOnTop,
      defaultWallpaper: defaultWallpaper ?? this.defaultWallpaper,
      conversationWallpapers:
          conversationWallpapers ?? this.conversationWallpapers,
      avatarStyles: avatarStyles ?? this.avatarStyles,
      recentEmojis: recentEmojis ?? this.recentEmojis,
      peerName: peerName ?? this.peerName,
      verifiedKey: verifiedKey == null ? this.verifiedKey : verifiedKey(),
    );
  }
}
