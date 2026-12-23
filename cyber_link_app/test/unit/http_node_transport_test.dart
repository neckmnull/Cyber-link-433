import 'dart:convert';
import 'dart:io';

import 'package:cyber_link_app/core/backend/http_node_transport_io.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('commands follow the firmware HTTP contract', () async {
    final server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    addTearDown(() => server.close(force: true));
    final seen = <String>[];
    server.listen((request) async {
      final body = await utf8.decodeStream(request);
      seen.add(
        '${request.method} ${request.uri.path} '
        '${request.headers.value('X-CyberLink')} '
        '${request.headers.contentType?.mimeType} '
        '${request.headers.contentLength == utf8.encode(body).length} '
        '${Uri.splitQueryString(body)} ${request.cookies.map((c) => c.value)}',
      );
      if (request.uri.path == '/api/send') {
        request.response.headers.set(
          'Set-Cookie',
          'sid=abc123; HttpOnly; SameSite=Strict; Path=/',
        );
      }
      request.response
        ..statusCode = request.method == 'GET' ? 200 : 409
        ..headers.contentType = ContentType('text', 'plain', charset: 'utf-8')
        ..write('Ждём ACK');
      await request.response.close();
    });
    final transport = HttpNodeTransport('http://127.0.0.1:${server.port}');

    expect((await transport.get('/api/state')).code, 200);
    final reply = await transport.post('/api/send', {'msg': 'а + б & в=100%'});
    expect(reply, (code: 409, body: 'Ждём ACK'));
    await transport.post('/api/haptic_test', const {});

    expect(
      seen[1],
      'POST /api/send 1 application/x-www-form-urlencoded true '
      '{msg: а + б & в=100%} ()',
    );
    expect(seen[2], contains('/api/haptic_test 1'));
    expect(seen[2], endsWith('(abc123)')); // the session is sent back
  });
}
