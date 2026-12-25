import 'dart:convert';
import 'dart:math' as math;
import 'dart:typed_data';

const _clRu =
    'АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюяЁё«»—–…№°±·';
const _dictionary = [
  "Я в порядке",
  "Жду на месте",
  "Нужна помощь",
  "Иду к вам",
  "Где вы?",
  "Связь стабильна",
  "батарея в норме",
  "Принято",
  "Точка ",
  "Лагерь",
  "@GEO",
  "@CHK",
  " на ",
  " не ",
  " по ",
  " за ",
  " в ",
  " у ",
  "при",
  "про",
  "ста",
  "сть",
  "ост",
  "ени",
  "ого",
  "ать",
  "ст",
  "но",
  "то",
  "на",
  "по",
  "не",
  "ра",
  "ко",
  "ов",
  "ен",
  "ал",
  "ор",
  "ли",
  "ер",
  "ро",
  "ан",
  "ре",
  "ни",
  "те",
  "ос",
  "во",
  "от",
  "та",
  "ка",
  "ет",
  "ом",
];

final _dictionaryOrder =
    List<int>.generate(_dictionary.length, (index) => index)..sort((a, b) {
      final byLength = _dictionary[b].length.compareTo(_dictionary[a].length);
      return byLength == 0 ? a.compareTo(b) : byLength;
    });

List<int> _encodeBody(String text, {required bool dictionary}) {
  final bytes = <int>[];
  for (var index = 0; index < text.length;) {
    final token = dictionary
        ? _dictionaryOrder
              .where((entry) => text.startsWith(_dictionary[entry], index))
              .firstOrNull
        : null;
    if (token != null) {
      bytes.add(0xcb + token);
      index += _dictionary[token].length;
      continue;
    }
    final first = text.codeUnitAt(index);
    final units = first >= 0xd800 && first <= 0xdbff && index + 1 < text.length
        ? 2
        : 1;
    final character = text.substring(index, index + units);
    if (first < 0x80) {
      bytes.add(first);
    } else {
      final code = _clRu.indexOf(character);
      if (code >= 0) {
        bytes.add(0x80 + code);
      } else {
        bytes
          ..add(0xff)
          ..addAll(utf8.encode(character));
      }
    }
    index += units;
  }
  return bytes;
}

/// Bytes of [text] after the radio has made it shorter, at most: a Russian
/// letter takes one byte, and a word both radios know takes two.
int radioTextBytes(String text) => math.min(
  utf8.encode(text).length,
  _encodeBody(text, dictionary: false).length,
);

/// The packet of the acoustic modem: CL-RU or CL-RU with a dictionary.
List<int> compressRadioText(String text) {
  final raw = utf8.encode(text);
  final clRu = _encodeBody(text, dictionary: false);
  final smaz = _encodeBody(text, dictionary: true);
  if (smaz.length <= clRu.length && smaz.length < raw.length) {
    return [2, ...smaz];
  }
  if (clRu.length < raw.length) return [1, ...clRu];
  return [0, ...raw];
}

String decompressRadioText(List<int> wire) {
  if (wire.isEmpty) throw const FormatException('Пустой пакет');
  final mode = wire.first & 0x7f;
  var end = wire.length;
  if (wire.first & 0x80 != 0) {
    while (end > 1 && wire[end - 1] == 0) {
      end--;
    }
    if (end < 2 || wire[--end] != 0x80) {
      throw const FormatException('Некорректное дополнение');
    }
  }
  if (mode == 0) return utf8.decode(wire.sublist(1, end));
  if (mode != 1 && mode != 2) {
    throw const FormatException('Неизвестный формат пакета');
  }

  final text = StringBuffer();
  for (var i = 1; i < end; i++) {
    final code = wire[i];
    if (code < 0x80) {
      text.writeCharCode(code);
    } else if (code == 0xff) {
      if (i + 1 >= end) throw const FormatException('Оборванный UTF-8');
      final lead = wire[i + 1];
      final length = lead >= 0xf0
          ? 4
          : lead >= 0xe0
          ? 3
          : 2;
      if (i + length >= end) throw const FormatException('Оборванный UTF-8');
      text.write(utf8.decode(wire.sublist(i + 1, i + length + 1)));
      i += length;
    } else if (mode == 2 && code >= 0xcb && code < 0xcb + _dictionary.length) {
      text.write(_dictionary[code - 0xcb]);
    } else if (code - 0x80 < _clRu.length) {
      text.write(_clRu[code - 0x80]);
    } else {
      throw const FormatException('Неизвестный код символа');
    }
  }
  return text.toString();
}

int radioCrc16(Iterable<int> bytes) {
  var crc = 0xffff;
  for (final byte in bytes) {
    crc ^= byte << 8;
    for (var bit = 0; bit < 8; bit++) {
      crc = ((crc << 1) ^ ((crc & 0x8000) == 0 ? 0 : 0x1021)) & 0xffff;
    }
  }
  return crc;
}

/// Text as sound between two phones: 600 bits a second, tones of 1200 and
/// 2200 Hz. Not encrypted: anybody near can record it.
class AcousticModem {
  static const sampleRate = 24000;
  static const baud = 600;
  static const _samplesPerBit = sampleRate ~/ baud;
  static const _mark = 1200;
  static const _space = 2200;

  static Uint8List frame(String text) {
    final payload = compressRadioText(text);
    if (payload.length > 0xffff) {
      throw const FormatException('Пакет слишком длинный');
    }
    final crc = radioCrc16(payload);
    return Uint8List.fromList([
      0x55,
      0x55,
      0x55,
      0x55,
      0xa5,
      0x5a,
      payload.length >> 8,
      payload.length & 0xff,
      ...payload,
      crc >> 8,
      crc & 0xff,
    ]);
  }

  static String? decodeFrame(List<int> bytes) {
    for (var i = 0; i + 6 < bytes.length; i++) {
      if (bytes[i] != 0xa5 || bytes[i + 1] != 0x5a) continue;
      final size = bytes[i + 2] << 8 | bytes[i + 3];
      final end = i + 4 + size;
      if (size == 0 || end + 1 >= bytes.length) continue;
      final payload = bytes.sublist(i + 4, end);
      if (radioCrc16(payload) != (bytes[end] << 8 | bytes[end + 1])) continue;
      try {
        return decompressRadioText(payload);
      } on FormatException {
        continue;
      }
    }
    return null;
  }

  static Uint8List modulate(List<int> frame) {
    final bits = <bool>[
      true,
      true,
      for (final byte in frame) ...[
        false,
        for (var bit = 0; bit < 8; bit++) byte & (1 << bit) != 0,
        true,
      ],
      true,
      true,
    ];
    final samples = ByteData(bits.length * _samplesPerBit * 2);
    var phase = 0.0;
    var sampleIndex = 0;
    for (final bit in bits) {
      final increment = 2 * math.pi * (bit ? _mark : _space) / sampleRate;
      for (var i = 0; i < _samplesPerBit; i++) {
        samples.setInt16(
          sampleIndex++ * 2,
          (math.sin(phase) * 20000).round(),
          Endian.little,
        );
        phase = (phase + increment) % (2 * math.pi);
      }
    }
    return samples.buffer.asUint8List();
  }

  /// Finds a packet in what the microphone has heard.
  static String? demodulate(Uint8List pcm) {
    // Nobody knows where a bit begins: try eight places within one.
    for (var offset = 0; offset < _samplesPerBit; offset += 5) {
      if (_demodulate(pcm, offset) case final text?) return text;
    }
    return null;
  }

  static String? _demodulate(Uint8List pcm, int offset) {
    final samples = ByteData.sublistView(pcm);
    final count = (pcm.length ~/ 2 - offset) ~/ _samplesPerBit;
    if (count < 10) return null;
    final bits = List<bool>.generate(count, (index) {
      final start = offset + index * _samplesPerBit;
      return _power(samples, start, _mark) >= _power(samples, start, _space);
    });
    int? byteAt(int at) {
      if (at + 9 >= count || bits[at] || !bits[at + 9]) return null;
      var byte = 0;
      for (var bit = 0; bit < 8; bit++) {
        if (bits[at + 1 + bit]) byte |= 1 << bit;
      }
      return byte;
    }

    for (var i = 0; i + 20 < count; i++) {
      if (byteAt(i) != 0xa5 || byteAt(i + 10) != 0x5a) continue;
      final bytes = <int>[];
      for (var at = i; byteAt(at) != null; at += 10) {
        bytes.add(byteAt(at)!);
      }
      if (decodeFrame(bytes) case final text?) return text;
    }
    return null;
  }

  static double _power(ByteData pcm, int start, int hz) {
    final coefficient = 2 * math.cos(2 * math.pi * hz / sampleRate);
    var older = 0.0;
    var previous = 0.0;
    for (var i = start; i < start + _samplesPerBit; i++) {
      final value =
          pcm.getInt16(i * 2, Endian.little) + coefficient * previous - older;
      older = previous;
      previous = value;
    }
    return previous * previous + older * older - coefficient * previous * older;
  }
}
