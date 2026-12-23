import 'package:flutter/material.dart';

import '../features/chats/presentation/chat_list_screen.dart'
    show ChatListScreen;
import '../features/device/presentation/device_screen.dart';
import '../features/network/presentation/network_screen.dart';
import '../features/settings/presentation/settings_screen.dart';
import '../shared/widgets/connection_indicator.dart';
import '../shared/widgets/device_icon.dart';
import '../shared/widgets/sos.dart';
import '../shared/widgets/ui_components.dart';
import 'state/app_controller.dart';
import 'theme/app_theme.dart';

/// Four-destination main navigation (docs/design/menu_requirements.md 2.1). Uses NavigationBar on phones and
/// NavigationRail on wide screens.
class AuthenticatedShell extends StatefulWidget {
  const AuthenticatedShell({super.key});

  @override
  State<AuthenticatedShell> createState() => _AuthenticatedShellState();
}

class _AuthenticatedShellState extends State<AuthenticatedShell> {
  int _index = 0;

  static const _destinations = <(String, Widget, Widget)>[
    ('Чаты', Icon(Icons.chat_bubble_outlined), Icon(Icons.chat_bubble)),
    ('Сеть', Icon(Icons.hub_outlined), Icon(Icons.hub)),
    ('Рация', DeviceIcon(), DeviceIcon()),
    ('Настройки', Icon(Icons.settings_outlined), Icon(Icons.settings)),
  ];

  Widget _badge(Widget child, int count) =>
      Badge(isLabelVisible: count > 0, label: Text('$count'), child: child);

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final wide = MediaQuery.sizeOf(context).width >= 720;
    final pages = IndexedStack(
      index: _index,
      children: const [
        ChatListScreen(),
        NetworkScreen(),
        DeviceScreen(),
        SettingsScreen(),
      ],
    );

    void select(int index) {
      controller.noteInteraction();
      setState(() => _index = index);
    }

    return Scaffold(
      body: SafeArea(
        bottom: false,
        child: Column(
          children: [
            if (controller.radio.isDemo) const DemoBanner(),
            const SosBanner(),
            Expanded(
              child: wide
                  ? Row(
                      children: [
                        NavigationRail(
                          selectedIndex: _index,
                          onDestinationSelected: select,
                          labelType: NavigationRailLabelType.all,
                          destinations: _destinations.map((d) {
                            final count = d.$1 == 'Чаты'
                                ? controller.radio.unreadCount
                                : 0;
                            return NavigationRailDestination(
                              icon: _badge(d.$2, count),
                              selectedIcon: _badge(d.$3, count),
                              label: Text(d.$1),
                            );
                          }).toList(),
                        ),
                        const VerticalDivider(width: 1),
                        Expanded(child: pages),
                      ],
                    )
                  : pages,
            ),
          ],
        ),
      ),
      floatingActionButton:
          controller.sosActive || controller.sosBusy || _index != 0
          ? null
          : FloatingActionButton(
              tooltip: 'Сигнал SOS',
              backgroundColor: kAlarmColor,
              foregroundColor: Colors.white,
              onPressed: () => askAndStartSos(context),
              child: const Icon(Icons.sos),
            ),
      bottomNavigationBar: wide
          ? null
          : NavigationBar(
              selectedIndex: _index,
              onDestinationSelected: select,
              destinations: _destinations.map((d) {
                final count = d.$1 == 'Чаты' ? controller.radio.unreadCount : 0;
                return NavigationDestination(
                  icon: _badge(d.$2, count),
                  selectedIcon: _badge(d.$3, count),
                  label: d.$1,
                );
              }).toList(),
            ),
    );
  }
}

/// App bar shared by all main screens: includes the global connection
/// indicator so the user always knows the current state.
class MainAppBar extends StatelessWidget implements PreferredSizeWidget {
  const MainAppBar({super.key, required this.title, this.actions = const []});

  final String title;
  final List<Widget> actions;

  @override
  Size get preferredSize => const Size.fromHeight(kToolbarHeight);

  @override
  Widget build(BuildContext context) {
    return AppBar(
      title: Text(title),
      actions: <Widget>[
        const ConnectionIndicator(),
        ...actions,
        const SizedBox(width: 4),
      ],
    );
  }
}
