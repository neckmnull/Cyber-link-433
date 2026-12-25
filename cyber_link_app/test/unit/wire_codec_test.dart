import 'dart:math';
import 'dart:convert';

import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('geo matches the web companion byte for byte', () {
    // Produced by frontend/companion/js/codec_clru.js.
    expect(
      encodeGeo(const GeoPoint(55.75222, 37.61556, 12)),
      '@GEOAFUSNgA5ZZQADA',
    );
    final geo = parseWire('SOS! Нужна помощь @GEO_8xWsv8ZQ4f__w');
    expect(geo.text, 'SOS! Нужна помощь');
    expect(geo.geo!.coordinates, '-33.85678, -151.21529');
    expect(geo.geo!.accuracyMeters, 65535);
  });

  test('a malformed position from the air stays plain text', () {
    final content = parseWire('@GEOaaaaaaaaaaaaab');
    expect(content.geo, isNull);
    expect(content.text, '@GEOaaaaaaaaaaaaab');
  });

  test('timer and quote are separated from the text', () {
    final content = parseWire('@TTL60 ${encodeReply(7, 'Где|вы?')}Уже иду');
    expect(content.ttlSeconds, 60);
    expect(content.quote, 'Где вы?');
    expect(content.text, 'Уже иду');
  });

  test('long text is split within the byte limit without losing words', () {
    final text = List.generate(60, (i) => 'слово$i').join(' ');
    final parts = splitText(text, 160);
    expect(parts.length, greaterThan(1));
    for (final part in parts) {
      expect(utf8.encode(part).length, lessThanOrEqualTo(160));
    }
    final joined = parts
        .map((part) => part.substring(part.indexOf(') ') + 2))
        .join(' ');
    expect(joined, text);
  });

  test('splitText keeps ZWJ emoji and regional flags intact', () {
    const family = '👨‍👩‍👧‍👦';
    final familyParts = splitText('${'a' * 140}$family ok', 160);
    expect(familyParts, hasLength(2));
    for (final part in familyParts) {
      expect(utf8.encode(part).length, lessThanOrEqualTo(160));
    }
    expect(familyParts[1], contains(family));
    expect(familyParts[0], isNot(contains('👨')));

    const kzFlag = '🇰🇿';
    final flagParts = splitText('${'a' * 146}$kzFlag ok ok ok', 160);
    expect(flagParts, hasLength(2));
    for (final part in flagParts) {
      expect(utf8.encode(part).length, lessThanOrEqualTo(160));
    }
    expect(flagParts[1], contains(kzFlag));
    expect(flagParts[0], isNot(contains('\u{1F1F0}')));
  });

  test(
    'malformed and mutated radio payloads never crash or invent coordinates',
    () {
      for (final point in [
        const GeoPoint(-91, 0, 0),
        const GeoPoint(90, 180.1, 0),
      ]) {
        expect(parseWire(encodeGeo(point)).geo, isNull);
      }
      final rng = Random(433);
      for (final seed in [
        '@GEOAFUSNgA5ZZQADA',
        '@R7|цитата|текст',
        '@CHKok:100:2|x',
        '@MEDred:1:abc|',
        '@POLLx|a;b',
      ]) {
        for (var i = 0; i < 2000; i++) {
          final pos = 2 + rng.nextInt(seed.length - 1);
          final noise = String.fromCharCodes(
            List.generate(rng.nextInt(90), (_) => rng.nextInt(65536)),
          );
          final wire = seed.replaceRange(
            pos,
            pos + rng.nextInt(seed.length - pos + 1),
            noise,
          );
          final parsed = parseWire(wire);
          parsed.field?.preview;
          if (parsed.geo case final p?) {
            expect(p.lat.abs(), lessThanOrEqualTo(90));
            expect(p.lon.abs(), lessThanOrEqualTo(180));
          }
        }
      }
    },
  );
}
