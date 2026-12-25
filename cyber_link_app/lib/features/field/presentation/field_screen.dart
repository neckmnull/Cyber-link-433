import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../shared/widgets/connection_indicator.dart';
import '../../../shared/widgets/ui_components.dart';
import 'compass_card.dart';
import 'foxhunt_card.dart';
import 'map_card.dart';
import 'terrain_card.dart';

/// Compass, map and what the radio waves meet on their way.
class FieldScreen extends StatelessWidget {
  const FieldScreen({super.key, required this.active});

  /// The tab is on the screen: only then the sensors work.
  final bool active;

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final radio = controller.radio;
    final node = radio.online ? radio.node : null;
    final shown = active && (ModalRoute.isCurrentOf(context) ?? true);
    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: const MainAppBar(title: 'Местность'),
      // Not a lazy list: the cards serve each other when scrolled away, and a
      // slider kept alive without a layout breaks the screen reader.
      body: SingleChildScrollView(
        padding: const EdgeInsets.only(bottom: 24),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SettingsGroup(
              rows: [
                SettingsTile(
                  icon: Icons.hub_outlined,
                  title: 'Сеть',
                  subtitle: [
                    linkStatusOf(radio).label,
                    if (node?.rssi case final rssi?) 'сигнал $rssi дБм',
                    'в очереди ${radio.queueCount}',
                  ].join(' · '),
                  onTap: () => Navigator.of(context).pushNamed('/network'),
                ),
              ],
            ),
            CompassCard(active: shown),
            if (controller.settings.advanced) const TerrainCard(),
            const MapCard(),
            if (controller.settings.advanced) FoxhuntCard(active: shown),
            const SizedBox(height: 8),
            SettingsGroup(
              rows: [
                SettingsTile(
                  icon: Icons.place_outlined,
                  title: 'Точки и маршрут',
                  subtitle: 'Метки, направление и расстояние, GPX',
                  onTap: () => Navigator.of(context).pushNamed('/points'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

/// A card of this tab: a title and what is under it.
class FieldPanel extends StatelessWidget {
  const FieldPanel({
    super.key,
    required this.title,
    required this.children,
    this.color,
  });

  final String title;
  final List<Widget> children;
  final Color? color;

  @override
  Widget build(BuildContext context) => Card(
    margin: const EdgeInsets.fromLTRB(16, 8, 16, 0),
    color: color,
    child: Padding(
      padding: const EdgeInsets.all(16),
      child: Column(
        spacing: 10,
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text(title, style: Theme.of(context).textTheme.titleLarge),
          ...children,
        ],
      ),
    ),
  );
}
