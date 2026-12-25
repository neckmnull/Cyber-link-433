import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:cyber_link_app/core/backend/acoustic_modem.dart';
import 'package:cyber_link_app/core/backend/field_codec.dart';
import 'package:cyber_link_app/core/backend/radio_math.dart';
import 'package:cyber_link_app/core/backend/route_codec.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/core/terrain.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:cyber_link_app/shared/models/trust.dart';
import 'package:flutter_test/flutter_test.dart';

final _terrain = Terrain(
  ByteData.sublistView(
    File('assets/terrain/sirius_srtm.bin').readAsBytesSync(),
  ),
);

void main() {
  test('time on air is the one of the simulator and of measure_link.py', () {
    // docs/PLAN_REVIEW_RU.md 2.2: 192 bytes take 307 ms on SF7 and 964 on SF9.
    expect(airtimeMs(192, 7), closeTo(307, 1));
    expect(airtimeMs(192, 9), closeTo(964, 1));
  });

  test('link budget gets 6 dB worse with every doubling of the distance', () {
    double margin(double km) =>
        linkBudget(km: km, sf: 7, powerDbm: 10, gainDb: 0).margin;
    expect(margin(2) - margin(4), closeTo(6.02, .01));
    expect(freeSpaceLossDb(1), closeTo(85.17, .01));
  });

  group('terrain', () {
    test('has the real heights and knows its edge', () {
      expect(_terrain.heightAt(43.4045, 39.956), lessThan(15)); // Sirius
      expect(_terrain.heightAt(43.6797, 40.2058), closeTo(545, 30));
      expect(_terrain.heightAt(43.35, 39.8), 0); // the sea
      expect(_terrain.heightAt(43.633, 40.285), greaterThan(2000)); // Aibga
      expect(_terrain.heightAt(55.75, 37.62), isNull); // Moscow
      expect(_terrain.heightAt(43.8, 40.5), isNotNull); // the corner itself
    });

    test('a ridge closes the way from the sea to Krasnaya Polyana', () {
      final p = TerrainProfile.between(
        _terrain,
        const GeoPoint(43.4045, 39.956, 5),
        const GeoPoint(43.6797, 40.2058, 5),
      )!;
      expect(p.km, closeTo(36.6, .5));
      expect(p.closed, isTrue);
      expect(p.lossDb, greaterThan(20));
      expect(p.samples.first.radius, 0);
      expect(p.samples.last.fraction, 1);
    });

    test('two boats see each other until the Earth bends', () {
      TerrainProfile sea(double lon) => TerrainProfile.between(
        _terrain,
        const GeoPoint(43.35, 39.72, 5),
        GeoPoint(43.35, lon, 5),
      )!;
      expect(sea(39.73).closed, isFalse);
      expect(sea(39.9).closed, isTrue); // 14 km, 2 m above the water
    });

    test('is not guessed outside of the map', () {
      expect(
        TerrainProfile.between(
          _terrain,
          const GeoPoint(43.4, 39.95, 5),
          const GeoPoint(55.75, 37.62, 5),
        ),
        isNull,
      );
      expect(_terrain.climb(const [GeoPoint(55, 37, 0)]), isNull);
    });
  });

  group('acoustic modem', () {
    const text = 'Связь стабильна · Сириус 📡';

    test('is heard through noise, quietly and from any moment', () {
      final clean = AcousticModem.modulate(AcousticModem.frame(text));
      final random = Random(433);
      for (final before in [0, 7, 1234, 24011]) {
        final heard = ByteData((before + clean.length ~/ 2 + 900) * 2);
        final sent = ByteData.sublistView(clean);
        for (var i = 0; i < heard.lengthInBytes ~/ 2; i++) {
          final at = i - before;
          final signal = at >= 0 && at < clean.length ~/ 2
              ? sent.getInt16(at * 2, Endian.little) ~/ 10
              : 0;
          heard.setInt16(
            i * 2,
            signal + random.nextInt(1200) - 600,
            Endian.little,
          );
        }
        expect(
          AcousticModem.demodulate(heard.buffer.asUint8List()),
          text,
          reason: '$before samples of noise before',
        );
      }
    });

    test('a damaged or empty record says nothing', () {
      final frame = AcousticModem.frame(text);
      frame[8] ^= 1;
      expect(AcousticModem.demodulate(AcousticModem.modulate(frame)), isNull);
      expect(AcousticModem.demodulate(Uint8List(0)), isNull);
      expect(AcousticModem.demodulate(Uint8List(48000)), isNull);
    });

    test('a Russian letter takes one byte', () {
      expect(radioTextBytes('Привет, Ёжик'), 12);
      expect(radioTextBytes('hello'), 5);
      expect(radioTextBytes('📡'), 4);
      expect(radioCrc16('123456789'.codeUnits), 0x29b1);
      for (final s in ['', 'Лагерь в 18:00', 'mixed текст №5 «ок»', '📡']) {
        expect(decompressRadioText(compressRadioText(s)), s);
      }
    });
  });

  group('route', () {
    final route = FieldRoute(
      points: [
        for (var i = 0; i < 30; i++) GeoPoint(43.4038 + i / 1000, 39.9562, 0),
      ],
      marks: [
        FieldMark('water', 43.5, 40.01, 0, DateTime(2026), caption: 'Брод <3'),
        FieldMark('custom', 43.51, 40.02, 0, DateTime(2026)),
      ],
    );

    test('comes back whole in any order, and not without a part', () {
      final texts = encodeRoute(route, transfer: 'abc12', budget: 160);
      expect(texts.every((t) => utf8Length(t) <= 160), isTrue);
      final note = parseField(texts.first)! as RouteNote;
      final parts = [
        for (final t in texts.skip(1)) parseField(t)! as RoutePart,
      ];
      expect(note.parts, parts.length);
      expect(parts.length, greaterThan(1));

      final back = decodeRoute(note, [...parts.reversed, parts.first])!;
      expect(back.points, hasLength(30));
      expect(back.points.last.lat, closeTo(43.4328, 1e-6));
      expect(back.marks.map((m) => m.title), ['Брод <3', 'Метка']);
      expect(back.marks.first.kind, 'water');
      expect(decodeRoute(note, parts.skip(1)), isNull);

      final broken = parts.first.body.startsWith('B') ? 'C' : 'B';
      expect(
        decodeRoute(note, [
          RoutePart(
            note.id,
            1,
            note.parts,
            broken + parts.first.body.substring(1),
          ),
          ...parts.skip(1),
        ]),
        isNull,
      );
    });

    test('nothing to send and too much to send are explained', () {
      expect(
        () => encodeRoute(const FieldRoute(), transfer: 'a', budget: 160),
        throwsFormatException,
      );
      expect(
        () => encodeRoute(
          FieldRoute(points: List.filled(250, const GeoPoint(43, 40, 0))),
          transfer: 'abc12',
          budget: 100,
        ),
        throwsFormatException,
      );
    });

    test('a forged packet stays harmless', () {
      const id = 'abc12-ffff';
      expect(parseField('@GPX1:$id:01/01:!!!'), isNull);
      expect(parseField('@FILEroute_sirius.gpx:0|GPX1 $id'), isNull);
      expect(
        decodeRoute(const RouteNote(id, 1), const [RoutePart(id, 1, 1, 'A')]),
        isNull,
      );
      expect(
        decodeRoute(const RouteNote(id, 1), const [
          RoutePart(id, 7, 1, 'AAAA'),
        ]),
        isNull,
      );
    });
  });
}
