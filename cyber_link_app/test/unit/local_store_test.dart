import 'dart:io';

import 'package:cyber_link_app/core/storage/local_store_io.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  final binding = TestWidgetsFlutterBinding.ensureInitialized();
  late Directory home;

  setUp(() {
    home = Directory.systemTemp.createTempSync('cyber-link-store');
    binding.defaultBinaryMessenger.setMockMethodCallHandler(
      const MethodChannel('plugins.flutter.io/path_provider'),
      (_) async => home.path,
    );
  });
  tearDown(() => home.deleteSync(recursive: true));

  test('settings survive a stop of the app at any moment', () async {
    expect(await readJson('settings'), isNull);
    await writeJson('settings', {'size': 1});
    final unfinished = File('${home.path}/stealthmesh/settings.json.tmp')
      ..writeAsStringSync('{"size":');
    expect(await readJson('settings'), {'size': 1}); // stopped while writing
    await writeJson('settings', {'size': 2});
    expect(await readJson('settings'), {'size': 2});
    expect(unfinished.existsSync(), isFalse);
  });
}
