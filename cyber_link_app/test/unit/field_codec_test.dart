import 'dart:math';

import 'package:cyber_link_app/core/backend/field_codec.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/core/geo.dart';
import 'package:cyber_link_app/features/field/presentation/field_tools.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('field formats round-trip in the Kotlin wire format', () {
    final chk = encodeCheckIn('help', 64, 3, 'Застряли | у реки');
    expect(chk, '@CHKhelp:64:3|Застряли   у реки');
    final c = parseField(chk)! as CheckIn;
    expect((c.statusLabel, c.battery, c.people), ('Нужна помощь', 64, 3));

    final med = encodeMedevac(
      'red',
      conscious: true,
      injury: 'Травма: нога',
      note: '',
    );
    expect(med, '@MEDred:1:Травма  нога|');
    expect((parseField(med)! as Medevac).conscious, isTrue);

    final poll = encodePoll('Куда идём?', ['Река', ' ', 'Хребет; верх'])!;
    expect(poll, '@POLLКуда идём?|Река;Хребет  верх');
    expect((parseField(poll)! as Poll).options, ['Река', 'Хребет  верх']);
    expect(encodePoll('Один вариант', ['Да']), isNull);

    final wx = parseField('@WX1013:540:2000:48|Ясно')! as Weather;
    expect((wx.pressureHpa, wx.altitudeM), (1013, 540));
  });

  test('anything out of range from the air stays plain text', () {
    for (final wire in [
      '@CHKok:250:3|x', // battery over 100
      '@CHKok:50:0|x', // nobody in the group
      '@MEDpurple:1:x|', // unknown urgency
      '@WX9999:0:0:0|', // impossible pressure
      '@POLLВопрос|Один',
      '@POLLВопрос|1;2;3;4;5',
      '@SKAB', // stroke with one point
      '@FILEa:99|x',
    ]) {
      expect(parseField(wire), isNull, reason: wire);
      expect(parseWire(wire).text, wire, reason: wire);
    }
  });

  test('sketch encodes within the byte budget and decodes to the grid', () {
    final stroke = [
      for (var i = 0; i < 200; i++) Point(i, (100 + 80 * sin(i / 20)).round()),
    ];
    final wire = encodeSketch([
      stroke,
      const [Point(10, 10), Point(250, 250)],
    ])!;
    expect(wire.length, lessThanOrEqualTo(120));
    final sketch = parseField(wire)! as Sketch;
    expect(sketch.strokes, hasLength(2));
    expect(sketch.strokes[1], const [Point(10, 10), Point(250, 250)]);
  });

  test('distance and bearing', () {
    // Moscow, Red Square to Saint Petersburg, Palace Square.
    final d = distanceMeters(55.7539, 37.6208, 59.9390, 30.3158);
    expect(d, closeTo(634000, 3000));
    expect(bearingDegrees(0, 0, 1, 0), closeTo(0, 1e-9));
    expect(bearingDegrees(0, 0, 0, 1), closeTo(90, 1e-9));
    expect(compassPoint(350), 'С');
    expect(compassPoint(225), 'ЮЗ');
    expect(formatDistance(1234), '1,23 км');
  });

  test('GPX escapes names', () {
    final gpx = buildGpx(
      [(name: 'Вода <родник>', lat: 1, lon: 2)],
      const [],
      DateTime.utc(2026),
    );
    expect(gpx, contains('<name>Вода &lt;родник&gt;</name>'));
    expect(gpx, isNot(contains('<rte>')));
  });

  test('group poll votes track each member separately by name', () {
    final pollWire = encodePoll('Куда идём?', ['Север', 'Юг'])!;
    final poll = ChatMessage(
      id: 'p1',
      nodeId: 1,
      wire: pollWire,
      text: pollWire,
      field: parseField(pollWire),
      createdAt: DateTime.utc(2026),
      status: MessageStatus.delivered,
      incoming: false,
      group: true,
    );
    final quote = String.fromCharCodes(poll.preview.runes.take(28));
    ChatMessage vote(String id, String who, String option) => ChatMessage(
      id: id,
      nodeId: 2,
      wire: '@R1|$quote|$kVotePrefix$option',
      text: '$kVotePrefix$option',
      quote: quote,
      createdAt: DateTime.utc(2026),
      status: MessageStatus.received,
      incoming: true,
      group: true,
      who: who,
    );

    final votes = votesFor(poll, [
      poll,
      vote('v1', 'Аня', 'Север'),
      vote('v2', 'Борис', 'Юг'),
    ]);
    expect(votes.byVoter, {'Аня': 'Север', 'Борис': 'Юг'});

    final updated = votesFor(poll, [
      poll,
      vote('v1', 'Аня', 'Север'),
      vote('v2', 'Борис', 'Юг'),
      vote('v3', 'Аня', 'Юг'),
    ]);
    expect(updated.byVoter, {'Аня': 'Юг', 'Борис': 'Юг'});
  });
}
