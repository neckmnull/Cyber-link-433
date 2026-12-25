import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import 'field_screen.dart';
import 'map_screen.dart';
import 'map_view.dart';

/// The map in small; it opens to be drawn on.
class MapCard extends StatelessWidget {
  const MapCard({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    void open() => Navigator.of(context).pushNamed('/map');
    return FieldPanel(
      title: 'Офлайн-карта и маршруты',
      children: [
        const Text('Схема района Сириуса и Красной Поляны, без интернета.'),
        Material(
          clipBehavior: Clip.antiAlias,
          borderRadius: BorderRadius.circular(16),
          child: InkWell(
            onTap: open,
            // The picture lies on the ink; the button below does the same.
            child: const ExcludeSemantics(
              child: SizedBox(height: 200, child: MapView()),
            ),
          ),
        ),
        RouteSummary(controller: controller),
        Align(
          alignment: AlignmentDirectional.centerStart,
          child: FilledButton(
            onPressed: open,
            child: const Text('Открыть карту'),
          ),
        ),
      ],
    );
  }
}
