import 'package:cyber_link_app/core/backend/http_node_transport_io.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  test(
    'Android radio requests carry only the session cookie and encoded form',
    () async {
      const channel = MethodChannel('test/http');
      final messenger =
          TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
      final requests = <Map>[];
      messenger.setMockMethodCallHandler(channel, (call) async {
        requests.add(call.arguments as Map);
        return {
          'code': 200,
          'body': 'OK',
          if (requests.length == 1)
            'cookie': 'sid=abc; HttpOnly; SameSite=Strict; Path=/',
        };
      });
      addTearDown(() => messenger.setMockMethodCallHandler(channel, null));
      final transport = HttpNodeTransport.android(channel);
      await transport.post('/api/pin', {'pin': '1234'});
      await transport.post('/api/sos', {'active': '1', 'msg': 'SOS & помощь'});
      await transport.get('/api/state');
      expect(requests.first['cookie'], isNull);
      expect(requests[1]['cookie'], 'sid=abc');
      expect(requests[1]['path'], '/api/sos');
      expect(Uri.splitQueryString(requests[1]['form']), {
        'active': '1',
        'msg': 'SOS & помощь',
      });
      expect(requests.last['form'], isNull);
    },
  );
}
