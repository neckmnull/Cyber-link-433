import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/geo.dart';
import '../../../core/phone.dart';
import '../../../shared/widgets/ui_components.dart';
import 'route_export_stub.dart'
    if (dart.library.js_interop) 'route_export_web.dart';

typedef Waypoint = ({String name, double lat, double lon});

/// My marks and the drawn route.
Future<void> exportMap(BuildContext context) {
  final controller = AppControllerScope.of(context);
  final marks = [
    for (final m in controller.marks) (name: m.title, lat: m.lat, lon: m.lon),
  ];
  return exportGpx(context, marks, marks);
}

/// Writes a file on Android and in a browser, elsewhere copies the text. The
/// route is the drawn one, or [byMarks] when nothing is drawn.
Future<void> exportGpx(
  BuildContext context,
  List<Waypoint> places,
  List<Waypoint> byMarks,
) async {
  final gpx = gpxOf(context, places, byMarks);
  final String? note;
  if (kIsWeb) {
    downloadGpx(gpx);
    note = 'Файл GPX сохранён';
  } else if (onAndroid) {
    try {
      note = await saveGpxFile(gpx) ? 'Файл GPX сохранён' : null;
    } on PhoneRefused catch (error) {
      if (context.mounted) showAppSnackBar(context, error.reason);
      return;
    }
  } else {
    await Clipboard.setData(ClipboardData(text: gpx));
    note = 'GPX скопирован';
  }
  if (note != null && context.mounted) showAppSnackBar(context, note);
}

String gpxOf(
  BuildContext context,
  List<Waypoint> places,
  List<Waypoint> byMarks,
) {
  final route = AppControllerScope.of(context).route;
  return buildGpx(
    places,
    route.length < 2
        ? byMarks
        : [
            for (final (index, p) in route.indexed)
              (name: 'WP${index + 1}', lat: p.lat, lon: p.lon),
          ],
    DateTime.now(),
  );
}
