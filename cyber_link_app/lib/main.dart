import 'package:flutter/material.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import 'app/app.dart';
import 'app/state/app_controller.dart';
import 'core/backend/demo_node_transport.dart';
import 'core/backend/http_node_transport.dart';
import 'core/backend/radio_backend.dart';
import 'core/storage/settings_repository.dart';
import 'core/storage/user_profile_repository.dart';

/// `--dart-define=DEMO=true` runs the app on a pretend radio.
const bool _demo = bool.fromEnvironment('DEMO');

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  // In a browser the radio is always a pretend one.
  final stand = _demo || kIsWeb
      ? DemoNodeTransport(invite: 'Поход', nick: 'Lev')
      : null;
  final controller = AppController(
    stand: stand,
    background:
        !kIsWeb && !_demo && defaultTargetPlatform == TargetPlatform.android
        ? const MethodChannel('cyberlink/background')
        : null,
    radio: RadioBackend(stand ?? createNodeTransport()),
    settingsRepository: PersistentSettingsRepository(),
    userProfileRepository: PersistentUserProfileRepository(),
  );
  runApp(StealthMeshApp(controller: controller));
}
