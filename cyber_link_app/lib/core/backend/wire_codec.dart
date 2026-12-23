import 'dart:convert';
import 'dart:typed_data';

import '../../shared/models/message.dart';
import 'field_codec.dart';

// Text conventions shared with the web companion (frontend/companion/js):
// `@TTL<sec> `, `@R<id>|quote|text`, `@GEO<14 base64url chars>`; the field
// formats (@CHK, @MED, @WX, @POLL, @SK, @DROP, @FILE) are in field_codec.dart.
final _ttl = RegExp(r'^@TTL(\d{1,4}) ');
final _reply = RegExp(r'^@R\d+\|([^|]*)\|');
final _geo = RegExp(r'@GEO([A-Za-z0-9_-]{14})(?![A-Za-z0-9_-])');

int utf8Length(String text) => utf8.encode(text).length;

String encodeGeo(GeoPoint point) {
  final bytes = ByteData(10)
    ..setInt32(0, (point.lat * 1e5).round())
    ..setInt32(4, (point.lon * 1e5).round())
    ..setUint16(8, point.accuracyMeters.clamp(0, 65535));
  final encoded = base64Url.encode(bytes.buffer.asUint8List());
  return '@GEO${encoded.replaceAll('=', '')}';
}

String encodeReply(int nodeId, String quoted, {int maxBytes = 160}) {
  final clean = quoted.replaceAll(RegExp(r'[|\x00-\x1F\x7F]'), ' ').trim();
  final header = '@R$nodeId|';
  var quote = '';
  for (final rune in clean.runes.take(28)) {
    final next = quote + String.fromCharCode(rune);
    if (utf8Length('$header$next|') > maxBytes) break;
    quote = next;
  }
  return '$header$quote|';
}

typedef WireContent = ({
  String text,
  String? quote,
  GeoPoint? geo,
  int ttlSeconds,
  FieldPayload? field,
});

WireContent parseWire(String wire) {
  var text = wire;
  var ttlSeconds = 0;
  String? quote;
  GeoPoint? geo;
  if (_ttl.firstMatch(text) case final match?) {
    ttlSeconds = int.parse(match[1]!);
    text = text.substring(match.end);
  }
  if (_reply.firstMatch(text) case final match?) {
    quote = match[1];
    text = text.substring(match.end);
  }
  if (_geo.firstMatch(text) case final match?) {
    try {
      final bytes = ByteData.sublistView(base64Url.decode('${match[1]}=='));
      final point = GeoPoint(
        bytes.getInt32(0) / 1e5,
        bytes.getInt32(4) / 1e5,
        bytes.getUint16(8),
      );
      if (point.lat.abs() <= 90 && point.lon.abs() <= 180) {
        geo = point;
        text = text.replaceFirst(match[0]!, '').trim();
      }
    } on FormatException {
      // Not a real position: show the text as it came.
    }
  }
  final field = text.startsWith('@') ? parseField(text) : null;
  return (
    text: field == null ? text : '',
    quote: quote,
    geo: geo,
    ttlSeconds: ttlSeconds,
    field: field,
  );
}

/// Splits [text] into parts of at most [limit] UTF-8 bytes, numbered `(1/3) `.
List<String> splitText(String text, int limit, {String firstPrefix = ''}) {
  final firstLimit = limit - utf8Length(firstPrefix);
  if (utf8Length(text) <= firstLimit) return ['$firstPrefix$text'];
  // Reserve enough digits even if each rune takes a packet of its own.
  final numbering = 4 + 2 * text.length.toString().length;
  if (firstLimit < numbering + 4) throw ArgumentError('Packet too small');
  final parts = <String>[];
  var current = '';
  for (final rune in text.runes) {
    final char = String.fromCharCode(rune);
    final budget = (parts.isEmpty ? firstLimit : limit) - numbering;
    if (utf8Length(current + char) > budget) {
      final space = current.lastIndexOf(' ');
      final cut = space > current.length * 0.6 ? space : current.length;
      if (current.substring(0, cut).trim().isNotEmpty) {
        parts.add(current.substring(0, cut).trim());
      }
      current = current.substring(cut).trimLeft();
    }
    current += char;
  }
  if (current.trim().isNotEmpty) parts.add(current.trim());
  return [
    for (final (index, part) in parts.indexed)
      '${index == 0 ? firstPrefix : ''}(${index + 1}/${parts.length}) $part',
  ];
}
