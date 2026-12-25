import 'dart:convert';

import 'package:web/web.dart';

void downloadGpx(String gpx) {
  HTMLAnchorElement()
    ..href = 'data:application/gpx+xml;base64,${base64Encode(utf8.encode(gpx))}'
    ..download = 'cyber-link.gpx'
    ..click();
}
