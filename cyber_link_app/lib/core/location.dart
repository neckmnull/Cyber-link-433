import 'package:geolocator/geolocator.dart';

import '../shared/models/message.dart';

class LocationUnavailable implements Exception {
  const LocationUnavailable(this.reason);

  final String reason;
}

Future<GeoPoint> currentPosition() async {
  try {
    if (!await Geolocator.isLocationServiceEnabled()) {
      throw const LocationUnavailable('Включите геолокацию в телефоне.');
    }
    var permission = await Geolocator.checkPermission();
    if (permission == LocationPermission.denied) {
      permission = await Geolocator.requestPermission();
    }
    if (permission == LocationPermission.denied ||
        permission == LocationPermission.deniedForever) {
      throw const LocationUnavailable(
        'Нет доступа к геолокации. Разрешите его в настройках телефона.',
      );
    }
    final position = await Geolocator.getCurrentPosition(
      locationSettings: const LocationSettings(
        timeLimit: Duration(seconds: 20),
      ),
    );
    if (!(position.latitude.abs() <= 90 && position.longitude.abs() <= 180) ||
        !position.accuracy.isFinite) {
      throw const LocationUnavailable('Телефон вернул неверные координаты.');
    }
    return GeoPoint(
      position.latitude,
      position.longitude,
      position.accuracy.round(),
    );
  } on LocationUnavailable {
    rethrow;
  } on Exception {
    throw const LocationUnavailable(
      'Спутники не найдены. Выйдите на открытое место и повторите.',
    );
  }
}
