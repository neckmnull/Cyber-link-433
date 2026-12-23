import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/features/profiles/presentation/edit_own_profile_screen.dart';
import 'package:cyber_link_app/features/profiles/presentation/own_profile_screen.dart';
import 'package:cyber_link_app/features/profiles/presentation/profile_avatar.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

Size _visibleAvatarSize(WidgetTester tester) {
  final clip = find.descendant(
    of: find.byType(ProfileAvatar),
    matching: find.byType(ClipOval),
  );
  expect(clip, findsOneWidget);
  final extent = tester.getBottomRight(clip) - tester.getTopLeft(clip);
  return Size(extent.dx, extent.dy);
}

void main() {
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
    expect(_visibleAvatarSize(tester), const Size.square(36));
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
      expect(_visibleAvatarSize(tester), Size.square(diameter));
    }
  });
}
