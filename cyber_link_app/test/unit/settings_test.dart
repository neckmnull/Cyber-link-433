import 'package:flutter_test/flutter_test.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/core/storage/settings_repository.dart';

void main() {
  test('settings repository round-trips an immutable snapshot', () async {
    final repository = InMemorySettingsRepository();
    final original = await repository.load();
    expect(original.themeMode, AppThemeMode.system);
    expect(original.autoLock, AutoLock.minute1);

    final changed = original.copyWith(
      themeMode: AppThemeMode.dark,
      autoLock: AutoLock.seconds30,
      highContrast: true,
    );
    await repository.save(changed);

    expect(changed.themeMode, AppThemeMode.dark);
    expect(
      original.themeMode,
      AppThemeMode.system,
      reason: 'copyWith must not mutate',
    );
    expect((await repository.load()).themeMode, AppThemeMode.dark);
    expect((await repository.load()).highContrast, isTrue);
  });

  test('new visual settings survive JSON serialization independently', () {
    const wallpaper = ChatWallpaper(
      id: 'gradient-sunset',
      kind: WallpaperKind.gradient,
      colors: <int>[0xFFFF9E54, 0xFFE84D8A],
    );
    final globalWallpaper = const ChatWallpaper(
      id: 'solid-lavender',
      kind: WallpaperKind.solid,
      colors: <int>[0xFFE9DDF7],
    );
    final settings = const AppSettings().copyWith(
      largeTargets: true,
      palette: AppPalette.ocean,
      fontFamily: AppFontFamily.lora,
      defaultWallpaper: globalWallpaper,
      conversationWallpapers: <String, ChatWallpaper>{'chat-1': wallpaper},
      recentEmojis: <String>['😊', '✨'],
      peerName: 'Анна',
    );
    final restored = AppSettings.fromJson(settings.toJson());

    expect(restored.largeTargets, isTrue);
    expect(restored.palette, AppPalette.ocean);
    expect(restored.fontFamily, AppFontFamily.lora);
    expect(restored.blackWhiteAccent, AppBlackWhiteAccent.none);
    expect(restored.defaultWallpaper.id, 'solid-lavender');
    expect(restored.wallpaperFor('chat-1').id, 'gradient-sunset');
    expect(restored.wallpaperFor('chat-2').id, 'solid-lavender');
    expect(restored.recentEmojis, <String>['😊', '✨']);
    expect(restored.peerName, 'Анна');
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
