import 'dart:math';

const double _earthRadius = 6371008.8; // metres, mean radius

double _rad(double deg) => deg * pi / 180;

/// Great-circle distance in metres.
double distanceMeters(double lat1, double lon1, double lat2, double lon2) {
  final dLat = _rad(lat2 - lat1);
  final dLon = _rad(lon2 - lon1);
  final a =
      pow(sin(dLat / 2), 2) +
      cos(_rad(lat1)) * cos(_rad(lat2)) * pow(sin(dLon / 2), 2);
  return 2 * _earthRadius * asin(min(1, sqrt(a)));
}

/// Initial bearing from the first point to the second, 0–360° from true north.
double bearingDegrees(double lat1, double lon1, double lat2, double lon2) {
  final y = sin(_rad(lon2 - lon1)) * cos(_rad(lat2));
  final x =
      cos(_rad(lat1)) * sin(_rad(lat2)) -
      sin(_rad(lat1)) * cos(_rad(lat2)) * cos(_rad(lon2 - lon1));
  return (atan2(y, x) * 180 / pi + 360) % 360;
}

String compassPoint(double bearing) {
  const names = ['С', 'СВ', 'В', 'ЮВ', 'Ю', 'ЮЗ', 'З', 'СЗ'];
  return names[((bearing + 22.5) % 360 ~/ 45)];
}

String formatDistance(double meters) => meters < 1000
    ? '${meters.round()} м'
    : '${decimal(meters / 1000, meters < 10000 ? 2 : 1)} км';

/// As it is written in Russian: a comma and a real minus.
String decimal(double value, [int digits = 1]) =>
    value.toStringAsFixed(digits).replaceAll('.', ',').replaceAll('-', '−');

String _xml(String text) => text
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;');

/// GPX 1.1 with waypoints and, when there are two or more, a route through
/// [route] in the given order.
String buildGpx(
  List<({String name, double lat, double lon})> waypoints,
  List<({String name, double lat, double lon})> route,
  DateTime now,
) {
  String point(String tag, ({String name, double lat, double lon}) p) =>
      '<$tag lat="${p.lat.toStringAsFixed(6)}" lon="${p.lon.toStringAsFixed(6)}">'
      '<name>${_xml(p.name)}</name></$tag>';
  return [
    '<?xml version="1.0" encoding="UTF-8"?>',
    '<gpx version="1.1" creator="CyberLink-433" xmlns="http://www.topografix.com/GPX/1/1">',
    '  <metadata><time>${now.toUtc().toIso8601String()}</time></metadata>',
    for (final p in waypoints) '  ${point('wpt', p)}',
    if (route.length >= 2) ...[
      '  <rte><name>Маршрут CyberLink</name>',
      for (final p in route) '    ${point('rtept', p)}',
      '  </rte>',
    ],
    '</gpx>',
  ].join('\n');
}
