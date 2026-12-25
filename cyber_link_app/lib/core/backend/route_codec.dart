import 'dart:convert';
import 'dart:math';
import 'dart:typed_data';

import '../../shared/models/message.dart';
import '../../shared/models/trust.dart';
import 'acoustic_modem.dart' show radioCrc16;
import 'field_codec.dart';

/// Marks and a route drawn on the map.
class FieldRoute {
  const FieldRoute({this.points = const [], this.marks = const []});

  final List<GeoPoint> points;
  final List<FieldMark> marks;

  bool get isEmpty => points.isEmpty && marks.isEmpty;
}

const int _maxParts = 23;

/// A route does not fit into one packet. The first text is a header that every
/// version of the app can show, the others are parts of the points in base64.
/// The id ends with a checksum of the whole route.
///
/// Throws [FormatException] with an explanation for the user.
List<String> encodeRoute(
  FieldRoute route, {
  required String transfer,
  required int budget,
}) {
  if (route.isEmpty) {
    throw const FormatException('Сначала поставьте метку или точку маршрута.');
  }
  const tooLong = FormatException(
    'Маршрут слишком большой. Уберите часть точек.',
  );
  if (route.points.length > 255 || route.marks.length > 255) throw tooLong;
  final captions = BytesBuilder();
  for (final (index, mark) in route.marks.indexed) {
    final text = utf8.encode(mark.caption);
    if (text.isEmpty) continue;
    if (text.length > 255) throw tooLong;
    captions
      ..add([index, text.length])
      ..add(text);
  }
  final fixed = 2 + route.points.length * 8 + route.marks.length * 9;
  final data = ByteData(fixed + captions.length)
    ..setUint8(0, route.points.length)
    ..setUint8(1, route.marks.length);
  var at = 2;
  void place(double lat, double lon) {
    data
      ..setInt32(at, (lat * 1e6).round())
      ..setInt32(at + 4, (lon * 1e6).round());
    at += 8;
  }

  for (final p in route.points) {
    place(p.lat, p.lon);
  }
  final kinds = kMarkLabels.keys.toList();
  for (final m in route.marks) {
    place(m.lat, m.lon);
    data.setUint8(at++, kinds.indexOf(m.kind));
  }
  final bytes = data.buffer.asUint8List()..setAll(fixed, captions.takeBytes());
  final id = '$transfer-${radioCrc16(bytes).toRadixString(16).padLeft(4, '0')}';
  final body = base64Url.encode(bytes).replaceAll('=', '');
  final room = budget - '@GPX1:$id:00/00:'.length;
  final parts = (body.length / room).ceil();
  if (parts > _maxParts) throw tooLong;
  String two(int n) => '$n'.padLeft(2, '0');
  return [
    '@FILEroute_sirius.gpx:$parts|GPX1 $id',
    for (var i = 0; i < parts; i++)
      '@GPX1:$id:${two(i + 1)}/${two(parts)}:'
          '${body.substring(i * room, min((i + 1) * room, body.length))}',
  ];
}

/// Puts the parts together; null while some are missing or damaged.
FieldRoute? decodeRoute(RouteNote note, Iterable<RoutePart> received) {
  final parts = <int, String>{
    for (final part in received)
      if (part.id == note.id && part.of == note.parts) part.number: part.body,
  };
  if (parts.length != note.parts) return null;
  try {
    final bytes = base64Url.decode(
      base64Url.normalize(
        [for (var i = 1; i <= note.parts; i++) parts[i] ?? '*'].join(),
      ),
    );
    if (radioCrc16(bytes) != int.parse(note.id.split('-').last, radix: 16)) {
      return null;
    }
    final data = ByteData.sublistView(bytes);
    var at = 2;
    (double, double) place() {
      final lat = data.getInt32(at) / 1e6, lon = data.getInt32(at + 4) / 1e6;
      at += 8;
      if (lat.abs() > 90 || lon.abs() > 180) throw const FormatException();
      return (lat, lon);
    }

    final points = <GeoPoint>[];
    for (var i = 0; i < bytes[0]; i++) {
      final (lat, lon) = place();
      points.add(GeoPoint(lat, lon, 0));
    }
    final kinds = kMarkLabels.keys.toList();
    final marks = <({double lat, double lon, String kind})>[];
    for (var i = 0; i < bytes[1]; i++) {
      final (lat, lon) = place();
      marks.add((lat: lat, lon: lon, kind: kinds[bytes[at++]]));
    }
    final captions = <int, String>{};
    while (at < bytes.length) {
      final text = bytes.sublist(at + 2, at + 2 + bytes[at + 1]);
      captions[bytes[at]] = cleanText(utf8.decode(text), 60);
      at += 2 + text.length;
    }
    final now = DateTime.now();
    return FieldRoute(
      points: points,
      marks: [
        for (final (index, m) in marks.indexed)
          FieldMark(
            m.kind,
            m.lat,
            m.lon,
            0,
            now,
            caption: captions[index] ?? '',
          ),
      ],
    );
  } on FormatException {
    return null;
  } on RangeError {
    return null;
  }
}
