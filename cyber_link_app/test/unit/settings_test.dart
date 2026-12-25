import 'package:flutter_test/flutter_test.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/core/storage/settings_repository.dart';
import 'package:cyber_link_app/shared/models/avatar_style.dart';

void main() {
  test('legacy palette names migrate cleanly', () {
    final material = AppSettings.fromJson({
      'palette': 'materialYou',
      'themeMode': 'dark',
    });
    expect(material.palette, AppPalette.sirius);
    expect(material.themeMode, AppThemeMode.dark);

    final amber = AppSettings.fromJson({
      'palette': 'amber',
      'themeMode': 'dark',
    });
    expect(amber.palette, AppPalette.ocean);
    expect(amber.themeMode, AppThemeMode.dark);

    final mono = AppSettings.fromJson({
      'palette': 'monoOrange',
      'themeMode': 'dark',
    });
    expect(mono.palette, AppPalette.blackWhite);
    expect(mono.blackWhiteAccent, AppBlackWhiteAccent.orange);
  });

  test('settings repository round-trips an immutable snapshot', () async {
    final repository = InMemorySettingsRepository();
    final original = await repository.load();
    expect(original.themeMode, AppThemeMode.system);
    expect(original.autoLock, AutoLock.minute1);

    final changed = original.copyWith(
      themeMode: AppThemeMode.dark,
      autoLock: AutoLock.seconds30,
      highContrast: true,
      pureBlackDark: true,
      reducedMotion: true,
    );
    await repository.save(changed);

    expect(changed.themeMode, AppThemeMode.dark);
    expect(
      original.themeMode,
      AppThemeMode.system,
      reason: 'copyWith must not mutate',
    );
    final loaded = await repository.load();
    expect(loaded.themeMode, AppThemeMode.dark);
    expect(loaded.highContrast, isTrue);
    expect(loaded.pureBlackDark, isTrue);
    expect(loaded.reducedMotion, isTrue);
  });

  test('new visual settings survive JSON serialization independently', () {
    const wallpaper = ChatWallpaper(
      id: 'gradient-sunset',
      kind: WallpaperKind.gradient,
      colors: <int>[0xFFFF9E54, 0xFFE84D8A],
    );
    const globalWallpaper = ChatWallpaper(
      id: 'solid-lavender',
      kind: WallpaperKind.solid,
      colors: <int>[0xFFE9DDF7],
    );
    final settings = const AppSettings().copyWith(
      largeTargets: true,
      palette: AppPalette.sirius,
      fontFamily: AppFontFamily.lora,
      defaultWallpaper: globalWallpaper,
      conversationWallpapers: <String, ChatWallpaper>{'chat-1': wallpaper},
      avatarStyles: const <String, AvatarStyle>{
        'profile': AvatarStyle(
          tint: AvatarTint.purple,
          shape: AvatarShape.clover,
        ),
      },
      recentEmojis: <String>['😊', '✨'],
      peerName: 'Анна',
    );
    final restored = AppSettings.fromJson(settings.toJson());

    expect(restored.largeTargets, isTrue);
    expect(restored.palette, AppPalette.sirius);
    expect(restored.fontFamily, AppFontFamily.lora);
    expect(restored.blackWhiteAccent, AppBlackWhiteAccent.none);
    expect(restored.defaultWallpaper.id, 'solid-lavender');
    expect(restored.wallpaperFor('chat-1').id, 'gradient-sunset');
    expect(restored.wallpaperFor('chat-2').id, 'solid-lavender');
    expect(restored.profileAvatar().tint, AvatarTint.purple);
    expect(restored.profileAvatar().shape, AvatarShape.clover);
    expect(restored.recentEmojis, <String>['😊', '✨']);
    expect(restored.peerName, 'Анна');
  });

  test('removed wallpaper patterns retain their solid base color', () {
    final restored = AppSettings.fromJson({
      'defaultWallpaper': {
        'id': 'pattern-dots',
        'kind': 'pattern',
        'pattern': 'dots',
        'colors': [0xFFD9CCE8],
      },
      'conversationWallpapers': {
        'chat-1': {
          'id': 'pattern-waves',
          'kind': 'pattern',
          'pattern': 'waves',
          'colors': [0xFFEBD0B7],
        },
      },
    });

    expect(restored.defaultWallpaper.kind, WallpaperKind.solid);
    expect(restored.defaultWallpaper.colors, [0xFFD9CCE8]);
    expect(restored.wallpaperFor('chat-1').kind, WallpaperKind.solid);
    expect(restored.wallpaperFor('chat-1').colors, [0xFFEBD0B7]);
    expect(restored.defaultWallpaper.toJson(), isNot(contains('pattern')));
  });

  test('existing avatar outlines migrate to filled shapes', () {
    for (final (old, shape) in [
      ('none', AvatarShape.circle),
      ('circle', AvatarShape.circle),
      ('wave', AvatarShape.wave),
      ('flower', AvatarShape.flower),
    ]) {
      final migrated = AvatarStyle.fromJson({'tint': 'blue', 'outline': old});
      expect(migrated.tint, AvatarTint.blue);
      expect(migrated.shape, shape);
      expect(AvatarStyle.fromJson(migrated.toJson()).shape, shape);
    }
  });

  test('invalid stored enum values fall back to safe defaults', () {
    final restored = AppSettings.fromJson(<String, Object?>{
      'fontFamily': 'missing-font',
      'palette': 'invalid-palette',
      'largeTargets': true,
    });
    expect(restored.fontFamily, AppFontFamily.robotoFlex);
    expect(restored.palette, AppPalette.ocean);
    expect(restored.largeTargets, isTrue);
  });

  test('auto-lock options expose honest durations', () {
    expect(AutoLock.immediately.duration, Duration.zero);
    expect(AutoLock.seconds30.duration, const Duration(seconds: 30));
    expect(AutoLock.minute1.duration, const Duration(minutes: 1));
    expect(AutoLock.minutes5.duration, const Duration(minutes: 5));
    expect(AutoLock.manual.duration, isNull);
  });
}
