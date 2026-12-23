import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:cyber_link_app/app/theme/app_theme.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/core/storage/user_profile_repository.dart';
import 'package:cyber_link_app/core/storage/user_profile_repository_contract.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/shared/models/user_profile.dart';

void main() {
  test('user profile defaults and JSON round-trip', () {
    final profile = UserProfile.demo();
    expect(profile.nickname, 'Вы');
    expect(profile.publicId, 'SM-LOCAL');
    expect(profile.initials, 'В');
    expect(profile.hasAvatar, isFalse);

    final restored = UserProfile.fromJson(profile.toJson());
    expect(restored.nickname, profile.nickname);
    expect(restored.publicId, profile.publicId);
    expect(restored.visibility, ProfileVisibility.contacts);
  });

  test('bio is truncated to the maximum length', () {
    final profile = UserProfile(
      id: 'local',
      nickname: 'A',
      bio: 'а' * (kMaxBioLength + 10),
      publicId: 'SM-1',
    );
    expect(profile.bio.length, kMaxBioLength);
  });

  test('updateProfile persists changes through the repository', () async {
    final repository = InMemoryUserProfileRepository();
    final controller = AppController(
      radio: RadioBackend(DemoNodeTransport()),
      userProfileRepository: repository,
    );
    await controller.initialize();
    expect(controller.profile.nickname, 'Вы');

    final saved = await controller.updateProfile(
      nickname: 'Анна',
      username: 'anna',
      bio: 'Привет',
    );
    expect(saved, isTrue);
    expect(controller.profile.nickname, 'Анна');
    expect(controller.profile.username, 'anna');
    expect(controller.profile.bio, 'Привет');

    final reloaded = await repository.load();
    expect(reloaded.nickname, 'Анна');
    expect(reloaded.username, 'anna');
  });

  test('updateProfile rejects an empty nickname', () async {
    final controller = AppController(radio: RadioBackend(DemoNodeTransport()));
    await controller.initialize();
    final saved = await controller.updateProfile(nickname: '   ');
    expect(saved, isFalse);
    expect(controller.error, isNotNull);
    expect(controller.profile.nickname, 'Вы');
  });

  test('theme roles use the exact reference colors', () {
    final cases = <(AppPalette, Brightness, int, int, int)>[
      (AppPalette.ocean, Brightness.light, 0xFF5B88B2, 0xFFFBF9E4, 0xFF122C4F),
      (
        AppPalette.blackWhite,
        Brightness.light,
        0xFF000000,
        0xFFFFFFFF,
        0xFF000000,
      ),
    ];
    for (final (palette, brightness, primary, surface, onSurface) in cases) {
      final theme = buildAppTheme(
        const AppSettings().copyWith(palette: palette),
        brightness,
      );
      expect(theme.colorScheme.primary, Color(primary));
      expect(theme.colorScheme.surface, Color(surface));
      expect(theme.colorScheme.onSurface, Color(onSurface));
    }
  });

  test('blackWhite orange accent replaces interactive roles only', () {
    final theme = buildAppTheme(
      const AppSettings().copyWith(
        palette: AppPalette.blackWhite,
        blackWhiteAccent: AppBlackWhiteAccent.orange,
      ),
      Brightness.light,
    );
    expect(theme.colorScheme.primary, const Color(kBlackWhiteAccentOrange));
    expect(theme.colorScheme.secondary, const Color(kBlackWhiteAccentOrange));
    expect(theme.colorScheme.surface, const Color(0xFFFFFFFF));
    expect(theme.colorScheme.onSurface, const Color(0xFF000000));
  });

  test('palette collection contains exactly the two required themes', () {
    expect(AppPalette.values.length, 2);
    expect(kAppPalettes, AppPalette.values);
    expect(kPaletteHexColors[AppPalette.ocean], [
      0xFF122C4F,
      0xFFFBF9E4,
      0xFF000000,
      0xFF5B88B2,
    ]);
    expect(kPaletteHexColors[AppPalette.blackWhite], [0xFF000000, 0xFFFFFFFF]);
    expect(kPaletteHexColors.length, 2);
  });
}
