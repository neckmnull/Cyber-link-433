import 'package:flutter/material.dart';

import '../features/chats/presentation/chat_list_screen.dart'
    show ChatListScreen;
import '../features/device/presentation/device_screen.dart';
import '../features/field/presentation/field_screen.dart';
import '../features/settings/presentation/settings_screen.dart';
import '../shared/widgets/connection_indicator.dart';
import '../shared/widgets/sos.dart';
import '../shared/widgets/ui_components.dart';
import 'state/app_controller.dart';
import 'theme/app_theme.dart';
import 'theme/navigation_icon.dart';

/// Four-destination main navigation (docs/design/menu_requirements.md 2.1). Uses NavigationBar on phones and
/// NavigationRail on wide screens.
class AuthenticatedShell extends StatefulWidget {
  const AuthenticatedShell({super.key});

  @override
  State<AuthenticatedShell> createState() => _AuthenticatedShellState();
}

class _AuthenticatedShellState extends State<AuthenticatedShell>
    with SingleTickerProviderStateMixin {
  int _index = 0;
  int _visible = 0;
  late final AnimationController _tabMotion =
      AnimationController(vsync: this, duration: Durations.long1, value: 1)
        ..addListener(() {
          if (_tabMotion.value >= .35 && _visible != _index) {
            setState(() => _visible = _index);
          }
        });

  static const _destinations = <(String, Widget, Widget)>[
    (
      'Чаты',
      NavigationIcon(NavigationSymbol.chat),
      NavigationIcon(NavigationSymbol.chat, selected: true),
    ),
    (
      'Местность',
      NavigationIcon(NavigationSymbol.compass),
      NavigationIcon(NavigationSymbol.compass, selected: true),
    ),
    (
      'Рация',
      NavigationIcon(NavigationSymbol.radio),
      NavigationIcon(NavigationSymbol.radio, selected: true),
    ),
    ('Настройки', Icon(Icons.settings_outlined), Icon(Icons.settings)),
  ];

  @override
  void dispose() {
    _tabMotion.dispose();
    super.dispose();
  }

  Widget _badge(Widget child, int count) =>
      Badge(isLabelVisible: count > 0, label: Text('$count'), child: child);

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final wide = MediaQuery.sizeOf(context).width >= 720;
    final reduced = MediaQuery.disableAnimationsOf(context);
    final tabPages = IndexedStack(
      index: _visible,
      children: [
        const ChatListScreen(),
        FieldScreen(active: _visible == 1),
        const DeviceScreen(),
        const SettingsScreen(),
      ],
    );
    final pages = AnimatedBuilder(
      animation: _tabMotion,
      child: tabPages,
      builder: (context, child) {
        final t = _tabMotion.value;
        final outgoing = t < .35;
        final progress = outgoing ? t / .35 : (t - .35) / .65;
        final eased = Curves.easeInOutCubicEmphasized.transform(
          progress.clamp(0, 1),
        );
        return IgnorePointer(
          ignoring: outgoing,
          child: Opacity(
            opacity: outgoing ? 1 - eased : eased,
            child: Transform.scale(
              scale: outgoing || reduced ? 1 : .92 + .08 * eased,
              child: child,
            ),
          ),
        );
      },
    );

    void select(int index) {
      controller.noteInteraction();
      if (index == _index) return;
      setState(() {
        _index = index;
        if (reduced) _visible = index;
      });
      if (reduced) {
        _tabMotion.value = 1;
        return;
      }
      _tabMotion.duration = Durations.long1;
      if (_tabMotion.value >= .35) _tabMotion.forward(from: 0);
    }

    return Scaffold(
      body: SafeArea(
        bottom: false,
        child: Column(
          children: [
            if (controller.radio.isDemo) const DemoBanner(),
            const SosBanner(),
            const RadioStatusBar(),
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
                                ? controller.radio.totalUnreadCount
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
          : MediaQuery.withClampedTextScaling(
              // The longest label still fits on a phone 320 wide.
              maxScaleFactor: 1.15,
              child: NavigationBar(
                selectedIndex: _index,
                onDestinationSelected: select,
                destinations: _destinations.map((d) {
                  final count = d.$1 == 'Чаты'
                      ? controller.radio.totalUnreadCount
                      : 0;
                  return NavigationDestination(
                    icon: _badge(d.$2, count),
                    selectedIcon: _badge(d.$3, count),
                    label: d.$1,
                  );
                }).toList(),
              ),
            ),
    );
  }
}

/// App bar shared by the main screens.
class MainAppBar extends StatelessWidget implements PreferredSizeWidget {
  const MainAppBar({
    super.key,
    required this.title,
    this.actions = const [],
    this.leading,
  });

  final String title;
  final List<Widget> actions;
  final Widget? leading;

  @override
  Size get preferredSize => const Size.fromHeight(kToolbarHeight);

  @override
  Widget build(BuildContext context) {
    return AppBar(
      leading: leading,
      title: Text(title),
      actions: <Widget>[...actions, const SizedBox(width: 4)],
    );
  }
}
