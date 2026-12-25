import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/app/theme/app_theme.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/features/contacts/presentation/contacts_screen.dart';
import 'package:cyber_link_app/features/profiles/presentation/edit_own_profile_screen.dart';
import 'package:cyber_link_app/features/profiles/presentation/own_profile_screen.dart';
import 'package:cyber_link_app/features/profiles/presentation/profile_avatar.dart';
import 'package:cyber_link_app/shared/models/avatar_style.dart';
import 'package:cyber_link_app/shared/widgets/avatar.dart';
import 'package:cyber_link_app/shared/widgets/scalloped_clipper.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

Size _visibleAvatarSize(WidgetTester tester, Finder root) {
  final clip = find.descendant(of: root, matching: find.byType(ClipOval));
  expect(clip, findsOneWidget);
  final extent = tester.getBottomRight(clip) - tester.getTopLeft(clip);
  return Size(extent.dx, extent.dy);
}

void main() {
  testWidgets('rendered dark choice chips keep their label colors', (
    tester,
  ) async {
    for (final palette in [AppPalette.sirius, AppPalette.blackWhite]) {
      final theme = buildAppTheme(
        AppSettings(
          palette: palette,
          pureBlackDark: true,
          blackWhiteAccent: AppBlackWhiteAccent.orange,
        ),
        Brightness.dark,
      );
      await tester.pumpWidget(
        MaterialApp(
          theme: theme,
          home: Scaffold(
            body: Row(
              children: [
                ChoiceChip(
                  label: const Text('Круг'),
                  selected: false,
                  onSelected: (_) {},
                ),
                ChoiceChip(
                  label: const Text('Клевер'),
                  selected: true,
                  onSelected: (_) {},
                ),
              ],
            ),
          ),
        ),
      );
      await tester.pumpAndSettle();
      Color? ink(String label) => tester
          .widget<RichText>(
            find.descendant(
              of: find.text(label),
              matching: find.byType(RichText),
            ),
          )
          .text
          .style
          ?.color;
      expect(ink('Круг'), theme.colorScheme.onSurfaceVariant);
      expect(
        ink('Клевер'),
        palette == AppPalette.blackWhite
            ? theme.colorScheme.onPrimaryContainer
            : theme.colorScheme.onSecondaryContainer,
      );
    }
  });

  testWidgets('shape changes preserve initials, including interrupted morphs', (
    tester,
  ) async {
    Future<void> render(AvatarShape shape, {bool reduced = false}) async {
      await tester.pumpWidget(
        MaterialApp(
          home: MediaQuery(
            data: MediaQueryData(disableAnimations: reduced),
            child: Center(
              child: Avatar(
                initials: 'АБ',
                size: 96,
                animateShape: true,
                style: AvatarStyle(shape: shape),
              ),
            ),
          ),
        ),
      );
    }

    await render(AvatarShape.circle);
    final center = tester.getCenter(find.text('АБ'));
    for (final shape in AvatarShape.values) {
      await render(shape);
      await tester.pump(const Duration(milliseconds: 80));
      final path = tester
          .widget<ClipPath>(find.byType(ClipPath))
          .clipper!
          .getClip(const Size.square(96));
      expect(path.contains(const Offset(48, 48)), isTrue);
      expect(tester.getCenter(find.text('АБ')), center);
    }
    await tester.pumpAndSettle();
    await render(AvatarShape.circle, reduced: true);
    expect(find.byType(ClipOval), findsOneWidget);
  });

  testWidgets('avatar scales uniformly when only one axis is constrained', (
    tester,
  ) async {
    await tester.pumpWidget(
      const MaterialApp(
        home: Center(
          child: SizedBox(
            width: 80,
            height: 36,
            child: ProfileAvatar(initials: 'ПА'),
          ),
        ),
      ),
    );
    expect(
      _visibleAvatarSize(tester, find.byType(ProfileAvatar)),
      const Size.square(36),
    );
  });

  testWidgets('profile screens display circular photo avatars', (tester) async {
    final controller = AppController(radio: RadioBackend(DemoNodeTransport()));
    addTearDown(controller.dispose);
    const portrait = 'assets/brand/device_radio.png';
    await controller.updateProfile(nickname: 'Анна', avatarPath: portrait);

    final screens = [
      (const OwnProfileScreen(), 96.0),
      (const EditOwnProfileScreen(), 96.0),
    ];
    for (final (screen, diameter) in screens) {
      await tester.pumpWidget(
        AppControllerScope(
          controller: controller,
          child: MaterialApp(key: ValueKey(screen.runtimeType), home: screen),
        ),
      );
      await tester.pumpAndSettle();
      final avatar = tester.widget<ProfileAvatar>(find.byType(ProfileAvatar));
      expect(avatar.imagePath, portrait);
      expect(
        _visibleAvatarSize(tester, find.byType(ProfileAvatar)),
        Size.square(diameter),
      );
    }
  });

  testWidgets('contact avatar saves its own color and radio silhouette', (
    tester,
  ) async {
    final transport = DemoNodeTransport()..e2ee = true;
    final radio = RadioBackend(transport);
    await radio.refresh();
    await radio.unlock('1234');
    final controller = AppController(radio: radio);
    addTearDown(controller.dispose);

    await tester.pumpWidget(
      AppControllerScope(
        controller: controller,
        child: const MaterialApp(home: ContactsScreen()),
      ),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Настроить аватар'));
    await tester.pumpAndSettle();
    await tester.tap(find.widgetWithText(ChoiceChip, 'Лавандовый'));
    expect(find.widgetWithText(ChoiceChip, 'Волнистый круг'), findsOneWidget);
    expect(find.widgetWithText(ChoiceChip, 'Цветок'), findsOneWidget);
    expect(find.widgetWithText(ChoiceChip, 'Клевер'), findsOneWidget);
    await tester.tap(find.widgetWithText(ChoiceChip, 'Шестеренка'));
    await tester.tap(find.text('Сохранить аватар'));
    await tester.pumpAndSettle();

    final avatar = tester.widget<Avatar>(find.byType(Avatar));
    expect(avatar.initials, 'С');
    expect(avatar.style.tint, AvatarTint.purple);
    expect(find.byType(ClipOval), findsNothing);
    final clip = tester.widget<ClipPath>(
      find.descendant(of: find.byType(Avatar), matching: find.byType(ClipPath)),
    );
    final face = clip.child! as ColoredBox;
    expect(face.color, const Color(0xFFCFC1EC));
    expect((clip.clipper! as ScallopedClipper).lobes, 12);
    expect(avatar.style.shape, AvatarShape.flower);
    expect(controller.settings.profileAvatar().tint, AvatarTint.theme);
    final stored = AppSettings.fromJson(controller.settings.toJson());
    expect(stored.peerAvatar().shape, AvatarShape.flower);
  });

  testWidgets('profile photo coexists with custom avatar shape selection', (
    tester,
  ) async {
    final controller = AppController(radio: RadioBackend(DemoNodeTransport()));
    addTearDown(controller.dispose);
    const portrait = 'assets/brand/device_radio.png';
    await controller.updateProfile(nickname: 'Анна', avatarPath: portrait);

    await tester.pumpWidget(
      AppControllerScope(
        controller: controller,
        child: const MaterialApp(home: OwnProfileScreen()),
      ),
    );
    await tester.pumpAndSettle();
    expect(find.byType(Image), findsOneWidget);

    await tester.tap(find.text('Настроить аватар'));
    await tester.pumpAndSettle();
    final clover = find.widgetWithText(ChoiceChip, 'Клевер');
    await tester.ensureVisible(clover);
    await tester.pumpAndSettle();
    await tester.tap(clover);
    await tester.tap(find.text('Сохранить аватар'));
    await tester.pumpAndSettle();

    expect(controller.settings.profileAvatar().shape, AvatarShape.clover);
    expect(find.byType(Image), findsOneWidget);
    expect(
      find.descendant(
        of: find.byType(ProfileAvatar),
        matching: find.byType(ClipPath),
      ),
      findsOneWidget,
    );
  });

  testWidgets(
    'Avatar falls back to person or group icon when initials have no letters',
    (tester) async {
      await tester.pumpWidget(
        const MaterialApp(
          home: Scaffold(
            body: Row(
              children: [
                Avatar(initials: '123 !'),
                Avatar(initials: '#7', group: true),
                Avatar(initials: '', swatch: true, size: 18),
              ],
            ),
          ),
        ),
      );
      expect(find.byIcon(Icons.person_rounded), findsOneWidget);
      expect(find.byIcon(Icons.groups_rounded), findsOneWidget);
      expect(find.textContaining('1'), findsNothing);
      expect(find.textContaining('7'), findsNothing);
    },
  );
}
