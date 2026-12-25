import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:cyber_link_app/app/theme/app_theme.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/core/storage/user_profile_repository.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/shared/models/initials.dart';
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

  test('initialsFor keeps letters of any script, else the first digit', () {
    expect(initialsFor('📻 42 «анна» #7-мария'), 'АМ');
    expect(initialsFor('@alex (ёлка)'), 'AЁ');
    expect(initialsFor('  одинокий  '), 'О');
    expect(initialsFor('!!! 123 🤍'), '1');
    expect(initialsFor('!!! 🤍'), '');
    final numericProfile = UserProfile.demo().copyWith(nickname: '#42');
    expect(numericProfile.initials, '4');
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

  test('enabled controls, labels and outlines contrast across all themes', () {
    double ratio(Color first, Color second) {
      final a = first.computeLuminance() + .05;
      final b = second.computeLuminance() + .05;
      return a > b ? a / b : b / a;
    }

    for (final palette in AppPalette.values) {
      for (final mode in Brightness.values) {
        for (final amoled in [false, true]) {
          for (final accent
              in palette == AppPalette.blackWhite
                  ? AppBlackWhiteAccent.values
                  : [AppBlackWhiteAccent.none]) {
            final theme = buildAppTheme(
              AppSettings(
                palette: palette,
                pureBlackDark: amoled,
                blackWhiteAccent: accent,
              ),
              mode,
            );
            final c = theme.colorScheme;
            final button = theme.filledButtonTheme.style!;
            final surfaces = [
              c.surface,
              c.surfaceContainerLow,
              c.surfaceContainer,
              c.surfaceContainerHigh,
              c.surfaceContainerHighest,
            ];
            for (final (ink, fill) in [
              (
                button.foregroundColor?.resolve({}) ?? c.onPrimary,
                button.backgroundColor?.resolve({}) ?? c.primary,
              ),
              (c.onPrimary, c.primary),
              (c.onSecondary, c.secondary),
              (c.onTertiary, c.tertiary),
              (c.onError, c.error),
              (c.onPrimaryContainer, c.primaryContainer),
              (c.onSecondaryContainer, c.secondaryContainer),
              (c.onTertiaryContainer, c.tertiaryContainer),
              (c.onErrorContainer, c.errorContainer),
              (c.onInverseSurface, c.inverseSurface),
              for (final surface in surfaces)
                for (final text in [
                  c.primary,
                  c.secondary,
                  c.tertiary,
                  c.onSurface,
                  c.onSurfaceVariant,
                  c.error,
                ])
                  (text, surface),
            ]) {
              expect(
                ratio(ink, fill),
                greaterThanOrEqualTo(4.5),
                reason: '$palette $mode amoled=$amoled $accent $ink on $fill',
              );
            }
            for (final surface in surfaces) {
              expect(
                ratio(c.outline, surface),
                greaterThanOrEqualTo(3.0),
                reason: 'outline $palette $mode amoled=$amoled on $surface',
              );
              expect(
                ratio(theme.iconTheme.color!, surface),
                greaterThanOrEqualTo(3.0),
                reason: 'icon $palette $mode amoled=$amoled on $surface',
              );
            }
          }
        }
      }
    }
  });

  test('theme preserves reference surfaces and monochrome primary', () {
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
      if (palette == AppPalette.blackWhite) {
        expect(theme.colorScheme.primary, Color(primary));
      } else {
        expect(palettePreviewColors(palette), contains(Color(primary)));
      }
      expect(theme.colorScheme.surface, Color(surface));
      expect(theme.colorScheme.onSurface, Color(onSurface));
    }
  });

  test('blackWhite orange accent is used as a background', () {
    final theme = buildAppTheme(
      const AppSettings().copyWith(
        palette: AppPalette.blackWhite,
        blackWhiteAccent: AppBlackWhiteAccent.orange,
      ),
      Brightness.light,
    );
    const accent = Color(kBlackWhiteAccentOrange);
    expect(theme.navigationBarTheme.indicatorColor, accent);
    expect(theme.navigationRailTheme.indicatorColor, accent);
    expect(theme.filledButtonTheme.style!.backgroundColor!.resolve({}), accent);
    expect(
      theme.filledButtonTheme.style!.foregroundColor!.resolve({}),
      Colors.black,
    );
    expect(theme.colorScheme.primary, Colors.black);
    expect(theme.colorScheme.secondary, Colors.black);
    expect(theme.colorScheme.surface, const Color(0xFFFFFFFF));
    expect(theme.colorScheme.onSurface, const Color(0xFF000000));
  });

  test('blackWhite palette stays grayscale except for the selected accent', () {
    for (final brightness in [Brightness.light, Brightness.dark]) {
      for (final accent in AppBlackWhiteAccent.values) {
        final theme = buildAppTheme(
          AppSettings(palette: AppPalette.blackWhite, blackWhiteAccent: accent),
          brightness,
        );
        final scheme = theme.colorScheme;
        if (accent.hex case final value?) {
          expect(theme.navigationBarTheme.indicatorColor, Color(value));
          expect(theme.floatingActionButtonTheme.backgroundColor, Color(value));
          expect(theme.chipTheme.selectedColor, scheme.primaryContainer);
          expect(scheme.primaryContainer, isNot(scheme.surface));
          expect(
            theme.textButtonTheme.style!.foregroundColor!.resolve({}),
            scheme.onSurface,
          );
          expect(
            theme.outlinedButtonTheme.style!.foregroundColor!.resolve({}),
            scheme.onSurface,
          );
        }
        for (final color in [
          theme.scaffoldBackgroundColor,
          scheme.surface,
          scheme.surfaceContainerLow,
          scheme.surfaceContainer,
          scheme.surfaceContainerHigh,
          scheme.surfaceContainerHighest,
          scheme.onSurface,
          scheme.onSurfaceVariant,
          if (accent == AppBlackWhiteAccent.none) scheme.primaryContainer,
          scheme.secondaryContainer,
          scheme.tertiaryContainer,
          scheme.error,
          scheme.errorContainer,
          scheme.outline,
          scheme.outlineVariant,
          scheme.primary,
          scheme.secondary,
          scheme.tertiary,
          scheme.onPrimary,
          scheme.onSecondary,
          scheme.onTertiary,
          scheme.onPrimaryContainer,
          scheme.onSecondaryContainer,
          scheme.onTertiaryContainer,
          ?theme.filledButtonTheme.style?.foregroundColor?.resolve({}),
        ]) {
          final rgb = color.toARGB32();
          expect((rgb >> 16) & 255, (rgb >> 8) & 255);
          expect((rgb >> 8) & 255, rgb & 255);
        }
      }
    }
  });

  test('palette collection includes the radio themes and preserves existing colors', () {
    expect(AppPalette.values.length, 6);
    expect(kAppPalettes, AppPalette.values);
    expect(kPaletteHexColors[AppPalette.ocean], [
      0xFF122C4F,
      0xFFFBF9E4,
      0xFF000000,
      0xFF5B88B2,
    ]);
    expect(kPaletteHexColors[AppPalette.blackWhite], [0xFF000000, 0xFFFFFFFF]);
    expect(kPaletteHexColors.keys, unorderedEquals(kAppPalettes));
  });

  test('AMOLED keeps text, status colors and control outlines readable', () {
    double contrast(Color first, Color second) {
      final a = first.computeLuminance();
      final b = second.computeLuminance();
      return a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05);
    }

    for (final palette in AppPalette.values) {
      for (final accent
          in palette == AppPalette.blackWhite
              ? AppBlackWhiteAccent.values
              : [AppBlackWhiteAccent.none]) {
        final theme = buildAppTheme(
          AppSettings(
            palette: palette,
            blackWhiteAccent: accent,
            pureBlackDark: true,
          ),
          Brightness.dark,
        );
        final scheme = theme.colorScheme;
        final name = [palette.name, accent.name].join('/');
        expect(scheme.surface, Colors.black, reason: name);
        if (accent.hex case final value?) {
          final ink = theme.filledButtonTheme.style!.foregroundColor!.resolve(
            {},
          )!;
          expect(
            contrast(ink, Color(value)),
            greaterThanOrEqualTo(4.5),
            reason: name,
          );
        }
        final card = scheme.surfaceContainerHighest;
        for (final (ink, background) in [
          (scheme.onSurface, card),
          (scheme.onSurfaceVariant, card),
          (scheme.onPrimary, scheme.primary),
          (scheme.onSecondary, scheme.secondary),
          (scheme.onTertiary, scheme.tertiary),
          (scheme.onError, scheme.error),
          (scheme.onPrimaryContainer, scheme.primaryContainer),
          (scheme.onSecondaryContainer, scheme.secondaryContainer),
          (scheme.onTertiaryContainer, scheme.tertiaryContainer),
          (scheme.onErrorContainer, scheme.errorContainer),
          for (final status in [
            scheme.primary,
            scheme.tertiary,
            scheme.error,
            scheme.onSurfaceVariant,
          ])
            (status, Color.alphaBlend(status.withValues(alpha: 0.12), card)),
        ]) {
          expect(
            contrast(ink, background),
            greaterThanOrEqualTo(4.5),
            reason: name,
          );
        }
        expect(
          contrast(scheme.outlineVariant, card),
          greaterThanOrEqualTo(3),
          reason: name,
        );
      }
    }
  });
}
