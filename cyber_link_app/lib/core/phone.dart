import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import '../shared/models/message.dart';

const _phone = MethodChannel('cyberlink/phone');
const _headings = EventChannel('cyberlink/compass');

/// Compass, sound, voice and files are written for Android only (Phone.kt).
bool get onAndroid =>
    !kIsWeb && defaultTargetPlatform == TargetPlatform.android;

class PhoneRefused implements Exception {
  const PhoneRefused(this.reason);

  final String reason;
}

Future<T?> _ask<T>(String method, [Map<String, Object?>? arguments]) async {
  try {
    return await _phone.invokeMethod<T>(method, arguments);
  } on PlatformException catch (error) {
    throw PhoneRefused(error.message ?? 'Телефон не выполнил команду');
  } on MissingPluginException {
    throw const PhoneRefused('Работает только в приложении на Android');
  }
}

/// 16-bit mono samples.
Future<void> playSound(Uint8List pcm, {required int rate, bool loop = false}) =>
    _ask('play', {'pcm': pcm, 'rate': rate, 'loop': loop});

Future<void> stopSound() async {
  try {
    await _ask<void>('stop');
  } on PhoneRefused {
    // Nothing was sounding.
  }
}

/// What the microphone hears in the next [seconds], 24 000 samples a second.
Future<Uint8List> recordSound({required int seconds}) async =>
    await _ask<Uint8List>('listen', {'seconds': seconds}) ?? Uint8List(0);

Future<void> speak(String text) => _ask('speak', {'text': text});

Future<void> stopSpeaking() async {
  try {
    await _ask<void>('hush');
  } on PhoneRefused {
    // Nothing was said.
  }
}

/// The user chooses the place. False: they changed their mind.
Future<bool> saveGpxFile(String gpx) async =>
    await _ask<bool>('saveGpx', {'gpx': gpx}) ?? false;

/// Where the top of the screen points, degrees from true north; null while off.
/// Listens only while at least one screen needs it.
class Compass extends ValueNotifier<double?> {
  Compass() : super(null);

  final Set<Object> _users = <Object>{};
  StreamSubscription<Object?>? _subscription;
  double _declination = 0;
  bool _trueNorth = false;

  /// How far off the phone says it may be; null: it does not say.
  double? error;

  /// False: the position is unknown, so the heading is from magnetic north.
  bool get trueNorth => _trueNorth;

  void start(Object user, {void Function(String reason)? onError}) {
    _users.add(user);
    _subscription ??= _headings.receiveBroadcastStream().listen(
      (event) {
        if (event case {'heading': final num heading}) {
          error = switch (event['error']) {
            final num degrees => degrees.toDouble(),
            _ => null,
          };
          value = (heading + _declination) % 360;
        }
      },
      onError: (Object error) {
        stop(user);
        onError?.call(
          error is PlatformException
              ? error.message ?? 'Компас недоступен'
              : 'Компас недоступен',
        );
      },
    );
  }

  void stop(Object user) {
    _users.remove(user);
    if (_users.isNotEmpty) return;
    unawaited(_subscription?.cancel());
    _subscription = null;
    error = null;
    value = null;
  }

  /// The needle shows magnetic north, in Sochi 8° away from the true one.
  Future<void> correctFor(GeoPoint here) async {
    try {
      _declination =
          await _ask<double>('declination', {
            'lat': here.lat,
            'lon': here.lon,
          }) ??
          0;
      _trueNorth = true;
    } on PhoneRefused {
      // Stays magnetic, and the screen says so.
    }
  }

  void forgetPlace() {
    _declination = 0;
    _trueNorth = false;
  }

  @override
  void dispose() {
    unawaited(_subscription?.cancel());
    super.dispose();
  }
}
