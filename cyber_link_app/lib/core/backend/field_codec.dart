import 'dart:math';

/// Field messages shared with the Kotlin app (android/.../core/ClRuCodec.kt)
/// and the web companion. Everything that comes from the air is checked
/// strictly: a message that does not fit its format is shown as plain text,
/// never repaired or guessed.
sealed class FieldPayload {
  const FieldPayload();

  /// One line for the chat list and replies.
  String get preview;
}

const Map<String, String> kCheckInLabels = <String, String>{
  'ok': 'Всё в норме',
  'move': 'В пути',
  'rest': 'На привале',
  'help': 'Нужна помощь',
};

const Map<String, String> kUrgencyLabels = <String, String>{
  'red': 'Экстренно',
  'yellow': 'Срочно',
  'green': 'Может идти сам',
};

const Map<String, String> kMarkLabels = <String, String>{
  'camp': 'Лагерь',
  'water': 'Вода',
  'hazard': 'Опасность',
  'relay': 'Точка связи',
  'custom': 'Метка',
};

class CheckIn extends FieldPayload {
  const CheckIn(this.status, this.battery, this.people, this.note);

  final String status;
  final int battery;
  final int people;
  final String note;

  String get statusLabel => kCheckInLabels[status] ?? 'Код «$status»';

  @override
  String get preview => 'Отметка: $statusLabel';
}

class Medevac extends FieldPayload {
  const Medevac(
    this.urgency, {
    required this.conscious,
    required this.injury,
    required this.note,
  });

  final String urgency;
  final bool conscious;
  final String injury;
  final String note;

  String get urgencyLabel => kUrgencyLabels[urgency]!;

  @override
  String get preview => 'Медкарта: $urgencyLabel, $injury';
}

class Weather extends FieldPayload {
  const Weather(
    this.pressureHpa,
    this.altitudeM,
    this.lux,
    this.magneticUt,
    this.note,
  );

  final int pressureHpa;
  final int altitudeM;
  final int lux;
  final int magneticUt;
  final String note;

  @override
  String get preview => 'Метеосводка: $pressureHpa гПа, $altitudeM м';
}

class Poll extends FieldPayload {
  const Poll(this.question, this.options);

  final String question;
  final List<String> options;

  @override
  String get preview => 'Опрос: $question';
}

class Sketch extends FieldPayload {
  const Sketch(this.strokes);

  /// Points on a 256×256 canvas.
  final List<List<Point<int>>> strokes;

  @override
  String get preview => 'Рисунок';
}

class DeadDrop extends FieldPayload {
  const DeadDrop(this.slot, this.body);

  final String slot;
  final String body;

  @override
  String get preview => 'Тайник $slot: $body';
}

class FileNote extends FieldPayload {
  const FileNote(this.name, this.chunks, this.previewText);

  final String name;
  final int chunks;
  final String previewText;

  @override
  String get preview => 'Файл: $name';
}

/// Announces a route that comes in [parts] messages after it (route_codec.dart).
class RouteNote extends FieldPayload {
  const RouteNote(this.id, this.parts);

  final String id;
  final int parts;

  @override
  String get preview => 'Маршрут и метки';
}

class RoutePart extends FieldPayload {
  const RoutePart(this.id, this.number, this.of, this.body);

  final String id;
  final int number;
  final int of;
  final String body;

  @override
  String get preview => 'Часть маршрута $number из $of';
}

/// A vote is an ordinary reply to the poll, so the Kotlin app shows it too.
const String kVotePrefix = 'Голос: ';

final _checkIn = RegExp(r'^@CHK([a-z]{1,8}):(\d{1,3}):(\d{1,2})\|([^|]*)$');
final _medevac = RegExp(
  r'^@MED(red|yellow|green):([01]):([^|]{1,24})\|([^|]*)$',
);
final _weather = RegExp(
  r'^@WX(\d{3,4}):(-?\d{1,4}):(\d{1,6}):(\d{1,3})\|([^|]*)$',
);
final _poll = RegExp(r'^@POLL([^|]{1,48})\|([^|]+)$');
final _sketch = RegExp(r'^@SK[A-Za-z0-9_.-]+$');
final _drop = RegExp(r'^@DROP([A-Za-z0-9_-]{1,8})\|([^|]*)$');
final _route = RegExp(
  r'^@FILEroute_sirius\.gpx:([1-9]\d?)\|GPX1 ([a-z0-9]{1,14}-[0-9a-f]{4})$',
);
final _routePart = RegExp(
  r'^@GPX1:([a-z0-9]{1,14}-[0-9a-f]{4}):(\d\d)/(\d\d):([A-Za-z0-9_-]+)$',
);
final _file = RegExp(r'^@FILE([^:|]{1,24}):(\d{1,2})\|([^|]*)$');

bool _within(int value, int low, int high) => value >= low && value <= high;

/// Returns null for ordinary text and for anything malformed.
FieldPayload? parseField(String text) {
  if (RegExp(r'[\x00-\x1F\x7F]').hasMatch(text)) return null;
  if (_checkIn.firstMatch(text) case final m?) {
    final battery = int.parse(m[2]!);
    final people = int.parse(m[3]!);
    if (!_within(battery, 0, 100) || !_within(people, 1, 20)) return null;
    return CheckIn(m[1]!, battery, people, m[4]!.trim());
  }
  if (_medevac.firstMatch(text) case final m?) {
    if (m[3]!.trim().isEmpty) return null;
    return Medevac(
      m[1]!,
      conscious: m[2] == '1',
      injury: m[3]!.trim(),
      note: m[4]!.trim(),
    );
  }
  if (_weather.firstMatch(text) case final m?) {
    final values = [for (var i = 1; i <= 4; i++) int.parse(m[i]!)];
    if (!_within(values[0], 500, 1100) ||
        !_within(values[1], -400, 9000) ||
        !_within(values[2], 0, 100000) ||
        !_within(values[3], 0, 500)) {
      return null;
    }
    return Weather(values[0], values[1], values[2], values[3], m[5]!.trim());
  }
  if (_poll.firstMatch(text) case final m?) {
    if (m[1]!.trim().isEmpty) return null;
    final options = [
      for (final option in m[2]!.split(';'))
        if (option.trim().isNotEmpty) option.trim(),
    ];
    if (options.length < 2 || options.length > 4) return null;
    if (options.any((o) => o.runes.length > 22)) return null;
    return Poll(m[1]!.trim(), options);
  }
  if (_sketch.hasMatch(text)) return decodeSketch(text);
  if (_drop.firstMatch(text) case final m?) {
    return DeadDrop(m[1]!, m[2]!.trim());
  }
  if (_route.firstMatch(text) case final m?) {
    return RouteNote(m[2]!, int.parse(m[1]!));
  }
  if (_routePart.firstMatch(text) case final m?) {
    return RoutePart(m[1]!, int.parse(m[2]!), int.parse(m[3]!), m[4]!);
  }
  if (_file.firstMatch(text) case final m?) {
    final chunks = int.parse(m[2]!);
    if (!_within(chunks, 1, 32)) return null;
    return FileNote(m[1]!.trim(), chunks, m[3]!.trim());
  }
  return null;
}

/// One line without control characters and [forbidden] ones.
String cleanText(String text, int maxRunes, {String forbidden = '|'}) {
  var out = text
      .replaceAll(RegExp(r'[\x00-\x1F\x7F]'), ' ')
      .replaceAll(RegExp('[${RegExp.escape(forbidden)}\n\r]'), ' ')
      .trim();
  if (out.runes.length > maxRunes) {
    out = String.fromCharCodes(out.runes.take(maxRunes)).trim();
  }
  return out;
}

String encodeCheckIn(String status, int battery, int people, String note) {
  assert(kCheckInLabels.containsKey(status));
  return '@CHK$status:${battery.clamp(0, 100)}:${people.clamp(1, 20)}|${cleanText(note, 48)}';
}

String encodeMedevac(
  String urgency, {
  required bool conscious,
  required String injury,
  required String note,
}) {
  assert(kUrgencyLabels.containsKey(urgency));
  final cleanInjury = cleanText(injury, 24, forbidden: '|:');
  return '@MED$urgency:${conscious ? 1 : 0}:${cleanInjury.isEmpty ? 'Не указано' : cleanInjury}|${cleanText(note, 48)}';
}

/// Null when there is no question or fewer than two options.
String? encodePoll(String question, List<String> options) {
  final q = cleanText(question, 48);
  final opts = [
    for (final o in options)
      if (cleanText(o, 22, forbidden: '|;').isNotEmpty)
        cleanText(o, 22, forbidden: '|;'),
  ].take(4).toList();
  if (q.isEmpty || opts.length < 2) return null;
  return '@POLL$q|${opts.join(';')}';
}

const String _b64 =
    'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';

Sketch? decodeSketch(String text) {
  if (!_sketch.hasMatch(text)) return null;
  final strokes = <List<Point<int>>>[];
  for (final segment in text.substring(3).split('.')) {
    if (segment.length < 4 || segment.length.isOdd) return null;
    strokes.add([
      for (var i = 0; i + 1 < segment.length; i += 2)
        Point(
          _b64.indexOf(segment[i]) * 4 + 2,
          _b64.indexOf(segment[i + 1]) * 4 + 2,
        ),
    ]);
  }
  return strokes.isEmpty ? null : Sketch(strokes);
}

/// Simplifies the strokes until they fit [maxBytes]; null if nothing to send.
String? encodeSketch(List<List<Point<int>>> strokes, {int maxBytes = 120}) {
  for (var eps = 1.0; eps < 200; eps *= 1.4) {
    final body = [
      for (final stroke in strokes)
        [
          for (final p in _simplify(stroke, eps))
            '${_b64[(p.x.clamp(0, 255)) >> 2]}${_b64[(p.y.clamp(0, 255)) >> 2]}',
        ].join(),
    ].where((s) => s.length >= 4).join('.');
    if (body.isEmpty) return null;
    if (body.length + 3 <= maxBytes) return '@SK$body';
  }
  return null;
}

/// Ramer–Douglas–Peucker, the same as the Kotlin and web versions.
List<Point<int>> _simplify(List<Point<int>> points, double eps) {
  if (points.length < 3) return points;
  final a = points.first;
  final b = points.last;
  final length = max(1.0, a.distanceTo(b));
  var best = -1.0;
  var index = 0;
  for (var i = 1; i < points.length - 1; i++) {
    final p = points[i];
    final d =
        ((b.x - a.x) * (a.y - p.y) - (a.x - p.x) * (b.y - a.y)).abs() / length;
    if (d > best) {
      best = d;
      index = i;
    }
  }
  if (best <= eps) return [a, b];
  final left = _simplify(points.sublist(0, index + 1), eps);
  return [
    ...left.sublist(0, left.length - 1),
    ..._simplify(points.sublist(index), eps),
  ];
}
