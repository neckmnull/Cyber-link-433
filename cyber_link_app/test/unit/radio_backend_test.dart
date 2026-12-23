import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/shared/widgets/connection_indicator.dart';

import 'dart:io';

import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/field_codec.dart';
import 'package:cyber_link_app/core/backend/node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:cyber_link_app/shared/models/node_state.dart';
import 'package:cyber_link_app/shared/models/trust.dart';
import 'package:flutter_test/flutter_test.dart';

/// Demo radio whose link can break before or after a command is received.
class _FlakyTransport extends DemoNodeTransport {
  _FlakyTransport({super.vault});

  bool down = false;
  bool loseRequest = false;
  bool loseReply = false;
  final List<String> sent = <String>[];

  @override
  Future<NodeReply> get(String path) {
    if (down) throw const SocketException('down');
    return super.get(path);
  }

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    if (down || loseRequest) throw const SocketException('down');
    if (path == '/api/send') sent.add(fields['msg']!);
    final reply = await super.post(path, fields);
    if (loseReply) throw const SocketException('reply lost');
    return reply;
  }
}

void main() {
  late _FlakyTransport transport;
  late RadioBackend radio;

  Future<void> poll([int times = 1]) async {
    for (var i = 0; i < times; i++) {
      await radio.refresh();
    }
  }

  Future<void> openPaired() async {
    transport = _FlakyTransport(vault: 'Armed')..e2ee = true;
    radio = RadioBackend(transport);
    await poll();
    expect(await radio.unlock('1234'), isNull);
  }

  List<String> outgoing() => [
    for (final m in radio.messages)
      if (!m.incoming) m.text,
  ];

  test('first start: codes, pairing, comparison, delivery', () async {
    transport = _FlakyTransport();
    radio = RadioBackend(transport);
    await poll();
    expect(radio.session, SessionState.closed);
    expect(
      await radio.provision('1234', '1234'),
      contains('два разных PIN-кода'),
    );
    expect(await radio.provision('1234', '9999'), isNull);
    expect(radio.session, SessionState.active);

    radio.send('Привет');
    await poll(2);
    expect(radio.messages.single.status, MessageStatus.queued);

    expect(await radio.startPairing(nearby: true), isNull);
    await poll();
    expect(radio.node!.pair, PairStep.compare);
    expect(radio.node!.sas, '482-915');
    expect(await radio.answerSas(matches: true), isNull);
    expect(radio.node!.pair, PairStep.awaitingPeer);
    await poll(4);
    expect(radio.node!.pair, PairStep.done);
    expect(radio.messages.first.text, 'Привет');
    expect(radio.messages.first.status, MessageStatus.delivered);
    expect(radio.messages.last.text, 'Принято');
    expect(radio.unreadCount, 1);
  });

  test('messages go out one at a time and in order', () async {
    await openPaired();
    radio
      ..send('один')
      ..send('два')
      ..send('три');
    await poll(12);
    expect(transport.sent, ['один', 'два', 'три']);
    expect(outgoing(), ['один', 'два', 'три']);
  });

  test('a lost reply does not send the message twice', () async {
    await openPaired();
    transport.loseReply = true;
    radio.send('важное');
    await poll();
    transport.loseReply = false;
    await poll(4);
    expect(transport.sent, ['важное']);
    expect(outgoing(), ['важное']);
    expect(radio.messages.first.status, MessageStatus.delivered);
  });

  test('a lost request is sent again', () async {
    await openPaired();
    transport.loseRequest = true;
    radio.send('важное');
    await poll(2);
    expect(transport.sent, isEmpty);
    transport.loseRequest = false;
    await poll(4);
    expect(transport.sent, ['важное']);
    expect(radio.messages.first.status, MessageStatus.delivered);
  });

  test('no answer from the peer is a failure that can be retried', () async {
    await openPaired();
    transport.peerReachable = false;
    radio.send('слышно?');
    await poll(4);
    expect(radio.messages.single.status, MessageStatus.failed);

    transport.peerReachable = true;
    radio.retry(radio.messages.single.id);
    await poll(4);
    expect(outgoing(), ['слышно?']);
    expect(radio.messages.first.status, MessageStatus.delivered);
  });

  test('history survives the 32-message window and repeated texts', () async {
    await openPaired();
    for (var i = 0; i < 40; i++) {
      transport.receive('ок');
      if (transport.messages.length > 32) transport.messages.removeAt(0);
      await poll();
    }
    expect(radio.messages.length, 40);
    expect(radio.unreadCount, 40);
  });

  test('line breaks are replaced: the firmware rejects them', () async {
    await openPaired();
    radio.send('раз\nдва');
    await poll(2);
    expect(transport.sent, ['раз два']);
  });

  test('a repeated alarm replaces the waiting one and goes first', () async {
    await openPaired();
    transport.e2ee = false;
    await poll();
    radio
      ..send('обычное')
      ..send('SOS! Нужна помощь', urgent: true)
      ..send('SOS! Нужна помощь', urgent: true);
    transport.e2ee = true;
    await poll(8);
    expect(transport.sent, ['SOS! Нужна помощь', 'обычное']);
  });

  test('disappearing message stays gone while the radio keeps it', () async {
    await openPaired();
    transport
      ..receive('@TTL1 секрет')
      ..receive('обычное');
    await poll();
    expect(radio.messages.length, 2);
    await Future<void>.delayed(const Duration(milliseconds: 1100));
    await poll(2);
    expect(radio.messages.single.text, 'обычное');
  });

  test('reboot closes the session and wipes the phone history', () async {
    await openPaired();
    transport.receive('личное');
    await poll();
    transport
      ..vault = 'Locked'
      ..e2ee = false
      ..messages.clear();
    await poll();
    expect(radio.session, SessionState.closed);
    expect(radio.messages, isEmpty);
    expect(radio.notice, isNotNull);
    expect(await radio.unlock('0000'), contains('Осталось попыток: 4'));
    expect(await radio.unlock('1234'), isNull);
    expect(radio.session, SessionState.active);
  });

  test(
    'a locked screen keeps the queue, wrong codes go to the radio',
    () async {
      await openPaired();
      transport.e2ee = false;
      await poll();
      radio.send('ждёт связи');
      radio.lock();
      expect(await radio.unlock('5555'), contains('Осталось попыток: 4'));
      expect(radio.session, SessionState.locked);
      expect(await radio.unlock('1234'), isNull);
      expect(outgoing(), ['ждёт связи']);
    },
  );

  test('locking the radio closes the session until the code', () async {
    await openPaired();
    transport.receive('личное');
    await poll();
    expect(await radio.lockRadio(), isNull);
    expect(radio.session, SessionState.closed);
    expect(radio.messages, isEmpty);
    expect(await radio.unlock('1234'), isNull);
    expect(radio.messages.single.text, 'личное');
  });

  test('one lost poll is not a lost link, two are', () async {
    await openPaired();
    transport.down = true;
    await poll();
    expect(radio.online, isTrue);
    await poll();
    expect(radio.online, isFalse);
    expect(await radio.startPairing(nearby: true), 'Нет связи с рацией.');
    transport.down = false;
    await poll();
    expect(radio.online, isTrue);
  });

  test('erasing keys closes the session and forgets the history', () async {
    await openPaired();
    transport.receive('личное');
    await poll();
    expect(await radio.zeroize(), isNull);
    expect(radio.session, SessionState.closed);
    expect(radio.messages, isEmpty);
  });

  test('the key is verified only when the confirmed exchange ends', () async {
    transport = _FlakyTransport(vault: 'Armed');
    radio = RadioBackend(transport);
    final verified = <String>[];
    radio.onVerified = verified.add;
    await poll();
    await radio.unlock('1234');
    await radio.startPairing(nearby: true);
    await poll(2);
    await radio.answerSas(matches: true);
    expect(verified, isEmpty); // the second radio has not confirmed
    await poll(2);
    expect(verified, ['1a2b-3c4d-5e6f-7a8b']);

    // Another exchange over the live channel, this time with another radio.
    transport.peerKey = 'ffff-0000-ffff-0000';
    await radio.startPairing(nearby: true);
    await poll(2);
    await radio.answerSas(matches: true);
    expect(verified, hasLength(1)); // the old channel is still the active one
    await poll(2);
    expect(verified.last, 'ffff-0000-ffff-0000');
  });

  test('trust follows the key, not the number of the radio', () async {
    await openPaired(); // keys agreed without this app
    await poll();
    expect(peerTrustOf(radio.node, null), PeerTrust.unverified);
    expect(peerTrustOf(radio.node, transport.peerKey), PeerTrust.verified);
    expect(peerTrustOf(radio.node, 'another'), PeerTrust.changed);
  });

  test('a repeated SOS does not push out a waiting medevac card', () async {
    await openPaired();
    transport.down = true;
    await poll(2);
    expect(
      radio.sendField(
        encodeMedevac('red', conscious: false, injury: 'Ожог', note: ''),
        urgent: true,
      ),
      isTrue,
    );
    radio.send('SOS! 1', urgent: true);
    radio.send('SOS! 2', urgent: true);
    expect(radio.messages.map((m) => m.preview), [
      'Медкарта: Экстренно, Ожог',
      'SOS! 2',
    ]);
  });

  test('a field message is sent whole or not at all', () async {
    await openPaired();
    final long = encodePoll('Щ' * 48, ['Щ' * 22, 'Ы' * 22, 'Э' * 22])!;
    expect(radio.sendField(long), isFalse);
    expect(outgoing(), isEmpty);
  });

  test(
    'SOS persists across lock, Wi-Fi loss, logout and phone restart',
    () async {
      var time = DateTime.utc(2026);
      final demo = DemoNodeTransport(vault: 'Locked', now: () => time);
      radio = RadioBackend(demo);
      await poll();
      await radio.unlock('1234');
      expect(await radio.setSos(true, message: 'SOS'), isNull);
      expect(radio.node!.sosSent, 1);
      radio.lock();
      time = time.add(const Duration(seconds: 65));
      radio.logout();
      radio = RadioBackend(demo);
      await poll();
      await radio.unlock('1234');
      expect(radio.node!.sos, isTrue);
      expect(radio.node!.sosSent, 3);
      expect(radio.messages, isEmpty);
      expect(radio.alerts, isEmpty);
      expect(await radio.setSos(false), isNull);
      time = time.add(const Duration(seconds: 60));
      await poll();
      expect(radio.node!.sos, isFalse);
      expect(radio.node!.sosSent, 3);
      expect(
        (await demo.post('/api/sos', {'active': '1', 'msg': 'я' * 49})).code,
        400,
      );
    },
  );

  test(
    'unreachable SOS is loud and never queued; lost reply checked by state',
    () async {
      await openPaired();
      final app = AppController(
        radio: radio,
        locate: () async => const GeoPoint(1, 2, 3),
      );
      addTearDown(app.dispose);
      transport.down = true;
      await app.startSos();
      expect(app.sosError, contains('SOS НЕ ЗАПУЩЕН'));
      expect(app.sosActive, isFalse);
      expect(radio.queueCount, 0);
      transport.down = false;
      await poll();
      transport.loseReply = true;
      await app.startSos();
      expect(app.sosActive, isTrue);
      expect(app.sosError, isNull);
      transport.down = true;
      await poll(2);
      await app.stopSos();
      expect(app.sosActive, isTrue);
      expect(app.sosError, contains('Остановка'));
      expect(transport.sent, isEmpty);
    },
  );

  test(
    'only authenticated last_rx_s controls link, only tx_ack delivered',
    () async {
      final now = DateTime.utc(2026);
      final demo = DemoNodeTransport(vault: 'Locked', now: () => now)
        ..e2ee = true;
      radio = RadioBackend(demo);
      await poll();
      await radio.unlock('1234');
      demo.receiveSos('SOS @GEOAFUSNgA5ZZQADA');
      demo.messages.add({'id': 1, 'st': 'other', 'text': '?'});
      await poll();
      expect(radio.messages.single.status, MessageStatus.unknown);
      expect(radio.unreadCount, 0);
      expect(radio.alerts.single, startsWith('SOS'));
      expect(linkStatusOf(radio).label, 'Ещё не слышали');
      demo.lastRx = now.subtract(const Duration(seconds: 119));
      await poll();
      expect(linkStatusOf(radio).label, 'На связи');
      demo.lastRx = now.subtract(const Duration(seconds: 120));
      await poll();
      expect(linkStatusOf(radio).label, 'Слышали 2 мин назад');
      expect(await radio.setRange('far'), isNull);
      await poll(2);
      expect(radio.node!.range, 'far');
      expect(radio.node!.rangeState, 'ok');
      await radio.setSos(true);
      expect(radio.node!.range, 'far');
    },
  );

  test(
    'quoted UTF-8, controls, numbering over 99 parts, rapid repeat',
    () async {
      await openPaired();
      transport.receive('😀' * 28 + '|\n');
      await poll();
      final quote = radio.messages.single;
      for (var i = 0; i < 2; i++) {
        radio.send('ж' * 9000, replyTo: quote, ttlSeconds: 3600);
      }
      final parts = radio.messages.skip(1);
      expect(parts.length, greaterThan(99));
      expect(parts.where((m) => m.quote != null), hasLength(1));
      final body = StringBuffer();
      for (final part in parts) {
        expect(utf8Length(part.wire), lessThanOrEqualTo(radio.textLimit));
        final parsed = parseWire(part.wire);
        expect(parsed.ttlSeconds, 3600);
        expect(parsed.text, isNot(contains('@')));
        body.write(parsed.text.replaceFirst(RegExp(r'^\(\d+/\d+\) '), ''));
      }
      expect(body.toString(), 'ж' * 9000);
      expect(radio.sendField('@CHKok:50:1|a\tb\nc'), isTrue);
      expect(radio.messages.last.wire, '@CHKok:50:1|a b c');
    },
  );

  test('Android backup disabled and notification service private', () {
    final manifest = File('android/app/src/main/AndroidManifest.xml')
        .readAsStringSync();
    expect(manifest, contains('android:allowBackup="false"'));
    expect(
      manifest,
      contains('android:foregroundServiceType="connectedDevice"'),
    );
    expect(manifest, contains('android:exported="false"'));
  });
}
