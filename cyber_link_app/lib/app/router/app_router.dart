import 'package:flutter/material.dart';

import '../../features/chats/presentation/conversation_screen.dart';
import '../../features/chats/presentation/favorites_screen.dart';
import '../../features/chats/presentation/message_details_screen.dart';
import '../../features/chats/presentation/wallpaper_screen.dart';
import '../../features/contacts/presentation/contacts_screen.dart';
import '../../features/contacts/presentation/find_screen.dart';
import '../../features/device/presentation/phone_tools_screen.dart';
import '../../features/device/presentation/radio_lab_screen.dart';
import '../../features/field/presentation/map_screen.dart';
import '../../features/field/presentation/points_screen.dart';
import '../../features/groups/presentation/group_members_screen.dart';
import '../../features/network/presentation/network_screen.dart';
import '../../features/pairing/presentation/pairing_screen.dart';
import '../../features/profiles/presentation/edit_own_profile_screen.dart';
import '../../features/profiles/presentation/own_profile_screen.dart';
import '../../features/security/presentation/security_screen.dart';
import '../../features/settings/presentation/settings_detail_screens.dart';

/// All navigation is defined in one place. Screens only push named routes.
class AppRouter {
  static Route<dynamic> onGenerateRoute(RouteSettings settings) {
    final args = settings.arguments;
    return MaterialPageRoute<dynamic>(
      settings: settings,
      builder: (context) => switch (settings.name) {
        '/conversation' => ConversationScreen(
          group: (args as ConversationScreenArgs?)?.group ?? false,
        ),
        '/groupMembers' => const GroupMembersScreen(),
        '/favorites' => const FavoritesScreen(),
        '/wallpaper' => WallpaperScreen(
          conversationId: (args as WallpaperScreenArgs?)?.conversationId,
        ),
        '/pair' => const PairingScreen(),
        '/contacts' => const ContactsScreen(),
        '/find' => FindScreen(number: args as String?),
        '/points' => const PointsScreen(),
        '/map' => const MapScreen(),
        '/network' => const NetworkScreen(),
        '/radioLab' => const RadioLabScreen(),
        '/phoneTool' => PhoneToolScreen(tool: args! as PhoneTool),
        '/messageDetails' => MessageDetailsScreen(id: args! as String),
        '/ownProfile' => const OwnProfileScreen(),
        '/editOwnProfile' => const EditOwnProfileScreen(),
        '/security' => const SecurityScreen(),
        '/appearance' => const AppearanceScreen(),
        '/typography' => const TypographyScreen(),
        '/accessibility' => const AccessibilityScreen(),
        '/about' => const AboutScreen(),
        _ => const UnknownRouteScreen(),
      },
    );
  }
}

class UnknownRouteScreen extends StatelessWidget {
  const UnknownRouteScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('Экран не найден')),
      body: const Center(
        child: Text('Этот раздел недоступен в текущей сборке.'),
      ),
    );
  }
}
