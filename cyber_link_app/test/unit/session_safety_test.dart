import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/http_node_transport_io.dart';
import 'package:cyber_link_app/core/backend/node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/features/network/presentation/network_screen.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:cyber_link_app/shared/models/node_state.dart';
import 'package:cyber_link_app/shared/models/trust.dart';
import 'package:flutter_test/flutter_test.dart';

/// A radio that answers exactly what the test says, at the moment it says.
class _Scripted implements NodeTransport {
  @override
  bool get isDemo => false;

  final Map<String, Object?> state = <String, Object?>{
    'vault': 'Armed',
    'session': 1,
    'peer_fp': 'A',
    'e2ee': true,
    'pair': 5,
    'sos': true,
    'msgs': <Object?>[
      <String, Object?>{'id': 5, 'st': 'rx', 'text': 'private'},
    ],
  };
  bool down = false;
  int sendCode = 202;
  int cardCode = 200;
  int radioCode = 200;
  String radioBody = 'OK';
  int pairCode = 200;
  String pairBody = 'OK';
  int wifiCode = 200;
  String wifiBody = 'OK';
  bool historyOpen = false;
  List<Map<String, Object?>>? customHistoryPage;
  int? customHistoryFirst;
  final List<String> posts = <String>[];
  final List<(String, Map<String, String>)> requests =
      <(String, Map<String, String>)>[];

  @override
  Future<NodeReply> get(String path) async {
    if (down) throw const SocketException('offline');
    return (code: 200, body: jsonEncode(state));
  }

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    posts.add('$path ${fields['msg'] ?? ''}'.trim());
    requests.add((path, Map<String, String>.of(fields)));
    if (path == '/api/radio') {
      return (code: radioCode, body: radioBody);
    }
    if (path == '/api/pair') {
      return (code: pairCode, body: pairBody);
    }
    if (path == '/api/wifi') {
      return (code: wifiCode, body: wifiBody);
    }
    if (path == '/api/sos' && !state.containsKey('sos')) {
      return (code: 409, body: 'refused');
    }
    if (path == '/api/history') {
      if (customHistoryPage != null) {
        return (
          code: cardCode,
          body: cardCode == 200
              ? jsonEncode(<String, Object?>{
                  'first': customHistoryFirst ?? 0,
                  'msgs': customHistoryPage,
                })
              : 'Карта не отвечает',
        );
      }
      final before = int.parse(fields['before']!);
      final first = before > 32 ? before - 32 : 0;
      return cardCode == 200
          ? (
              code: 200,
              body: jsonEncode(<String, Object?>{
                'first': first,
                'msgs': [
                  for (var i = first; i < before; i++)
                    <String, Object?>{
                      'id': i + 1,
                      'st': 'rx',
                      'text': 'c$i',
                      if (historyOpen && i.isEven) 'open': true,
                    },
                ],
              }),
            )
          : (code: cardCode, body: 'Карта не отвечает');
    }
    if (path == '/api/send') {
      return (
        code: sendCode,
        body: sendCode == 403 ? 'Сначала разблокируйте PIN' : 'reply',
      );
    }
    return (code: 200, body: 'OK');
  }
}

void main() {
  late _Scripted radio;
  late RadioBackend backend;

  List<String> shown() => [for (final m in backend.messages) m.text];
  List<String> kept() => [
    for (final m in backend.node?.messages ?? const []) m.text,
  ];
  List<String> sent() => [
    for (final p in radio.posts)
      if (p.startsWith('/api/send')) p,
  ];

  setUp(() async {
    radio = _Scripted();
    backend = RadioBackend(radio);
    await backend.refresh();
    expect(await backend.unlock('1234'), isNull);
    expect(shown(), ['private']);
    radio.posts.clear();
  });

  void expectClosed() {
    expect(backend.session, SessionState.closed);
    expect(shown(), isEmpty);
    expect(kept(), isEmpty, reason: 'the last snapshot keeps no texts');
  }

  test('a locked radio closes the chat even if the link drops', () async {
    radio.down = true;
    expect(await backend.lockRadio(), isNull);
    expectClosed();
  });

  test('a refusal means the radio is closed for this phone', () async {
    radio.sendCode = 403;
    backend.send('ping');
    await backend.refresh();
    expectClosed();
    expect(backend.notice, contains('PIN'));
  });

  test('erasing and logging out leave no texts in memory', () async {
    radio.down = true;
    await backend.zeroize();
    expectClosed();
    radio.down = false;
    await backend.refresh(); // the radio still answers this phone
    expectClosed();
  });

  test('the queue never goes to another radio', () async {
    radio.down = true;
    backend.send('A only');
    await backend.refresh();
    radio.down = false;
    radio.state.addAll({'session': 2, 'peer_fp': 'B'});
    await backend.refresh();
    await backend.refresh();
    expect(sent(), isEmpty);
    expect(backend.messages.last.status, MessageStatus.failed);
    // New keys of the same radio are not a reason to lose the message.
    backend.send('B only');
    await backend.refresh();
    expect(sent(), ['/api/send B only']);
  });

  test('a cancelled check never verifies the next radio', () async {
    for (final offline in [false, true]) {
      String? saved;
      backend.onVerified = (key) => saved = key;
      radio.state.addAll({'pair': 3, 'sas': '123-456', 'session': 1});
      await backend.refresh();
      radio.state.addAll({'pair': 4, 'sas': ''});
      await backend.answerSas(matches: true);
      if (offline) {
        radio.down = true; // the phone sees nothing of what happens next
        await backend.refresh();
        await backend.refresh();
        radio.down = false;
      } else {
        radio.state['pair'] = 0;
        await backend.refresh();
      }
      radio.state.addAll({'session': 2, 'peer_fp': 'B', 'pair': 5});
      await backend.refresh();
      expect(saved, isNull, reason: 'offline: $offline');
      expect(peerTrustOf(backend.node, saved), PeerTrust.unverified);
    }
  });

  test('a missing beacon state is not an answer', () async {
    radio.state.remove('sos');
    expect(await backend.setSos(false), isNotNull);
    expect(await backend.setSos(true), isNotNull);
  });

  test('a slow position fix does not reach the next session', () async {
    final fix = Completer<GeoPoint>();
    final controller = AppController(radio: backend, locate: () => fix.future);
    final request = controller.sendLocation();
    backend.logout();
    await backend.unlock('1234');
    fix.complete(const GeoPoint(55, 37, 5));
    expect(await request, isNotNull);
    await backend.refresh();
    expect(sent(), isEmpty);
  });

  test('nothing can be queued without a session', () async {
    backend.logout();
    backend.send('late');
    expect(backend.sendField('late'), isFalse);
    await backend.unlock('1234');
    await backend.refresh();
    expect(sent(), isEmpty);
  });

  test('a disappearing message goes on time without the link', () async {
    radio.state['msgs'] = <Object?>[
      <String, Object?>{'id': 7, 'st': 'rx', 'text': '@TTL1 secret'},
    ];
    await backend.refresh();
    expect(shown(), contains('secret'));
    radio.down = true;
    await Future<void>.delayed(const Duration(milliseconds: 1200));
    await backend.refresh();
    expect(shown(), isNot(contains('secret')));
  });

  // Entry number i of the talk, as the radio keeps the last 32 of `count`.
  void talk(int count, {bool old = false}) {
    final first = count > 32 ? count - 32 : 0;
    radio.state['older'] = first;
    radio.state['msgs'] = <Object?>[
      for (var i = first; i < count; i++)
        <String, Object?>{
          'id': i + 1,
          'st': 'rx',
          'text': 'c$i',
          if (old) 'old': true,
        },
    ];
  }

  test('older messages come from the card page by page, in order', () async {
    backend.logout();
    talk(80, old: true);
    await backend.unlock('1234');
    expect(shown(), [for (var i = 48; i < 80; i++) 'c$i']);
    expect(backend.messages.every((m) => m.old), isTrue);
    expect(backend.unreadCount, 0);
    radio.cardCode = 409;
    expect(await backend.loadOlder(), isNotNull);
    radio.cardCode = 200;
    radio.posts.clear();
    talk(82); // two more arrive before and between the pages
    await backend.refresh();
    final taps = [backend.loadOlder(), backend.loadOlder()]; // a double tap
    expect(await Future.wait(taps), [null, null]);
    expect(radio.posts, ['/api/history']);
    expect(await backend.loadOlder(), isNull);
    expect(shown(), [for (var i = 0; i < 82; i++) 'c$i']);
    expect(backend.hasOlder, isFalse);
    expect(await backend.loadOlder(), isNull);
  });

  test('messages missed by the phone are not lost', () async {
    backend.logout();
    talk(3);
    await backend.unlock('1234');
    backend.send('mine');
    await backend.refresh();
    talk(100); // the phone was away while 97 messages came
    await backend.refresh();
    expect(shown(), containsAllInOrder(['c68', 'c99']));
    expect(shown(), isNot(contains('c2')));
    while (backend.hasOlder) {
      expect(await backend.loadOlder(), isNull);
    }
    expect(shown()..remove('mine'), [for (var i = 0; i < 100; i++) 'c$i']);
    backend.clearHistory();
    expect(backend.hasOlder, isFalse);
  });

  // The radio first drops open SOS signals, also from the middle of its list.
  test('an SOS dropped by the radio does not repeat the talk', () async {
    Map<String, Object?> entry(int i, String st) => <String, Object?>{
      'id': i,
      'st': st,
      'text': '$st$i',
    };
    final list = <Object?>[
      entry(1, 'rx'),
      entry(2, 'sos'),
      entry(3, 'tx_ack'),
      entry(4, 'sos'),
      entry(5, 'rx'),
    ];
    radio.state['msgs'] = list;
    backend.logout();
    await backend.unlock('1234');
    var news = 0;
    backend.onIncoming = () => news++;
    radio.state['msgs'] = <Object?>[
      ...list.where((e) => e != list[1]),
      entry(6, 'rx'),
      entry(7, 'sos'),
    ];
    await backend.refresh();
    expect(shown(), ['rx1', 'tx_ack3', 'rx5', 'rx6']);
    expect(backend.alerts, ['sos7', 'sos4', 'sos2']);
    expect(news, 2);
  });

  test('an old message is current again only when it is sent again', () async {
    backend.logout();
    radio.state['msgs'] = <Object?>[
      <String, Object?>{'id': 1, 'st': 'tx_fail', 'text': 'x', 'old': true},
    ];
    await backend.unlock('1234');
    final message = backend.messages.single;
    expect(message.withStatus(MessageStatus.delivered).old, isTrue);
    radio.state['e2ee'] = false;
    await backend.refresh();
    backend.retry(message.id);
    expect(backend.messages.single.old, isFalse);
  });

  test('the callsign mode does not send without keys', () async {
    radio.state['e2ee'] = false;
    radio.state['callsign'] = 'R1ABC';
    await backend.refresh();
    backend.send('text');
    await backend.refresh();
    await backend.refresh();
    expect(sent(), isEmpty);
    expect(backend.queueCount, 1);
  });

  test('a page that comes after the lock is thrown away', () async {
    backend.logout();
    talk(80);
    await backend.unlock('1234');
    final page = backend.loadOlder();
    backend.logout();
    expect(await page, isNull);
    expectClosed();
  });

  test('control characters never reach the radio', () async {
    radio.state['msgs'] = <Object?>[];
    backend.send('one\ntwo\u0085three\u0000');
    await backend.refresh();
    expect(sent(), ['/api/send one two three']);
  });

  test('odd answers of the radio are not trusted', () async {
    for (final Object? value in [-1, 1.5, 'x', true, null]) {
      radio.state['last_rx_s'] = value;
      await backend.refresh();
      expect(backend.node!.lastRxSeconds, isNull, reason: '$value');
    }
    radio.state['msgs'] = <Object?>[
      null,
      7,
      <String, Object?>{'id': 'x', 'st': 'rx', 'text': 'bad id'},
      <String, Object?>{'id': 0, 'st': 'future', 'text': 'later firmware'},
    ];
    await backend.refresh();
    expect(backend.messages.last.status, MessageStatus.unknown);
    expect(shown(), isNot(contains('bad id')));

    final server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    addTearDown(() => server.close(force: true));
    server.listen((request) {
      request.response.add([0xc3, 0x28]); // not UTF-8
      request.response.close();
    });
    final broken = RadioBackend(
      HttpNodeTransport('http://127.0.0.1:${server.port}'),
    );
    await broken.refresh();
    expect(broken.online, isFalse);
    expect(broken.pollsFailed, 1);
  });

  test('key rotation and callsign fields parse strictly', () {
    final base = <String, Object?>{
      'vault': 'Armed',
      'msgs': <Object?>[
        <String, Object?>{'id': 1, 'st': 'rx', 'text': 'plain'},
      ],
    };
    final absent = NodeState.fromJson(base);
    expect(absent.keyDays, isNull);
    expect(absent.keyAgeHours, isNull);
    expect(absent.callsign, isNull);
    expect(absent.powerMw, isNull);
    expect(absent.messages.single.open, isFalse);

    for (final Object? bad in ['7', 0, 31, -1, 1.5, true, null]) {
      final parsed = NodeState.fromJson({...base, 'key_days': bad});
      expect(parsed.keyDays, isNull, reason: 'key_days: $bad');
    }
    for (final Object? bad in ['7', -1, 1.5, true, null]) {
      final parsed = NodeState.fromJson({...base, 'key_age_h': bad});
      expect(parsed.keyAgeHours, isNull, reason: 'key_age_h: $bad');
    }
    for (final Object? bad in [0, 31, -1, 1.5, true, null]) {
      final parsed = NodeState.fromJson({...base, 'callsign': bad});
      expect(parsed.callsign, isNull, reason: 'callsign: $bad');
    }
    for (final Object? bad in ['7', 0, 31, -1, 1.5, true, null]) {
      final parsed = NodeState.fromJson({...base, 'power_mw': bad});
      expect(parsed.powerMw, isNull, reason: 'power_mw: $bad');
    }
    for (final Object? bad in ['7', 0, 1, -1, 'true', null, false]) {
      final parsed = NodeState.fromJson({
        ...base,
        'msgs': [
          {'id': 1, 'st': 'rx', 'text': 'x', 'open': bad},
        ],
      });
      expect(parsed.messages.single.open, isFalse, reason: 'open: $bad');
    }

    for (final days in [1, 7, 30]) {
      expect(NodeState.fromJson({...base, 'key_days': days}).keyDays, days);
    }
    for (final hours in [0, 31, 120]) {
      expect(
        NodeState.fromJson({...base, 'key_age_h': hours}).keyAgeHours,
        hours,
      );
    }
    for (final callsign in ['', 'R1ABC', 'RA1/P']) {
      expect(
        NodeState.fromJson({...base, 'callsign': callsign}).callsign,
        callsign,
      );
    }
    for (final mw in [10, 1000]) {
      expect(NodeState.fromJson({...base, 'power_mw': mw}).powerMw, mw);
    }
    final openMsg = NodeState.fromJson({
      ...base,
      'msgs': [
        {'id': 1, 'st': 'rx', 'text': 'open', 'open': true},
      ],
    });
    expect(openMsg.messages.single.open, isTrue);
  });

  test('open flag survives withStatus, _merge, and loadOlder', () async {
    final original = ChatMessage(
      id: 'm1',
      wire: 'hi',
      text: 'hi',
      createdAt: DateTime.utc(2026),
      status: MessageStatus.transmitting,
      incoming: false,
      open: true,
    );
    expect(original.withStatus(MessageStatus.delivered).open, isTrue);
    expect(
      original.withStatus(MessageStatus.failed, error: 'err').open,
      isTrue,
    );

    radio.state['older'] = 2;
    radio.state['msgs'] = <Object?>[
      <String, Object?>{'id': 10, 'st': 'rx', 'text': 'in-open', 'open': true},
      <String, Object?>{'id': 11, 'st': 'rx', 'text': 'in-closed'},
    ];
    backend.logout();
    await backend.unlock('1234');
    expect(backend.messages.map((m) => (m.text, m.open)), [
      ('in-open', true),
      ('in-closed', false),
    ]);

    backend.send('open tx');
    await backend.refresh();
    radio.state['msgs'] = <Object?>[
      <String, Object?>{'id': 10, 'st': 'rx', 'text': 'in-open', 'open': true},
      <String, Object?>{'id': 11, 'st': 'rx', 'text': 'in-closed'},
      <String, Object?>{
        'id': 20,
        'st': 'tx_wait',
        'text': 'open tx',
        'open': true,
      },
    ];
    await backend.refresh();
    expect(
      backend.messages.last.open,
      isTrue,
      reason: 'matched outgoing message keeps open',
    );
    expect(backend.messages.last.status, MessageStatus.transmitting);

    radio.state['msgs'] = <Object?>[
      <String, Object?>{'id': 10, 'st': 'rx', 'text': 'in-open', 'open': true},
      <String, Object?>{'id': 11, 'st': 'rx', 'text': 'in-closed'},
      <String, Object?>{
        'id': 20,
        'st': 'tx_ack',
        'text': 'open tx',
        'open': true,
      },
    ];
    await backend.refresh();
    expect(backend.messages.last.status, MessageStatus.delivered);
    expect(backend.messages.last.open, isTrue);

    radio.historyOpen = true;
    expect(await backend.loadOlder(), isNull);
    expect(backend.messages.take(2).map((m) => (m.text, m.open)), [
      ('c0', true),
      ('c1', false),
    ]);
  });

  test('unlock and provision send UTC minutes since epoch', () async {
    radio.requests.clear();
    final beforePin = DateTime.now().millisecondsSinceEpoch ~/ 60000;
    expect(await backend.unlock('0000'), isNull);
    final afterPin = DateTime.now().millisecondsSinceEpoch ~/ 60000;
    final pinRequest = radio.requests.singleWhere((r) => r.$1 == '/api/pin');
    final pinMin = int.parse(pinRequest.$2['min']!);
    expect(pinMin, inInclusiveRange(beforePin, afterPin));

    radio.requests.clear();
    final beforeProv = DateTime.now().millisecondsSinceEpoch ~/ 60000;
    expect(await backend.provision('1234', '5678'), isNull);
    final afterProv = DateTime.now().millisecondsSinceEpoch ~/ 60000;
    final provRequest = radio.requests.singleWhere(
      (r) => r.$1 == '/api/provision',
    );
    final provMin = int.parse(provRequest.$2['min']!);
    expect(provMin, inInclusiveRange(beforeProv, afterProv));

    final fixedTime = DateTime.utc(2026, 6, 15, 10, 30, 45);
    final expectedMin =
        '${DateTime.utc(2026, 6, 15, 10, 30).millisecondsSinceEpoch ~/ 60000}';
    final fixedRadio = _Scripted();
    final fixedBackend = RadioBackend(fixedRadio, now: () => fixedTime);
    await fixedBackend.refresh();
    fixedRadio.requests.clear();
    expect(await fixedBackend.unlock('1234'), isNull);
    expect(
      fixedRadio.requests.singleWhere((r) => r.$1 == '/api/pin').$2['min'],
      expectedMin,
    );
    fixedRadio.requests.clear();
    expect(await fixedBackend.provision('1234', '5678'), isNull);
    expect(
      fixedRadio.requests
          .singleWhere((r) => r.$1 == '/api/provision')
          .$2['min'],
      expectedMin,
    );
  });

  test(
    'setKeyDays and setCallsign send one field and return 409 text',
    () async {
      radio.requests.clear();
      expect(await backend.setKeyDays(15), isNull);
      expect(radio.requests.single.$1, '/api/radio');
      expect(radio.requests.single.$2, {'key_days': '15'});

      radio.requests.clear();
      expect(await backend.setCallsign('r1abc'), isNull);
      expect(radio.requests.single.$1, '/api/radio');
      expect(radio.requests.single.$2, {'callsign': 'R1ABC'});

      radio.requests.clear();
      expect(await backend.setCallsign(''), isNull);
      expect(radio.requests.single.$1, '/api/radio');
      expect(radio.requests.single.$2, {'callsign': ''});

      radio.radioCode = 409;
      radio.radioBody = 'Нет карты памяти';
      expect(await backend.setKeyDays(10), 'Нет карты памяти');
      expect(await backend.setCallsign('R1ABC'), 'Нет карты памяти');
    },
  );

  test('key rotation plural endings match Russian grammar', () {
    expect(formatDays(1), '1 день');
    expect(formatDays(2), '2 дня');
    expect(formatDays(5), '5 дней');
    expect(formatDays(11), '11 дней');
    expect(formatDays(21), '21 день');
    expect(formatDays(22), '22 дня');
    expect(formatDays(30), '30 дней');
    expect(keyRotationLabel(1), 'Новые ключи каждый 1 день');
    expect(keyRotationLabel(7), 'Новые ключи каждые 7 дней');
    expect(keyRotationLabel(21), 'Новые ключи каждый 21 день');
    expect(keyRotationLabel(11), 'Новые ключи каждые 11 дней');
  });

  test('retry works for unknown and partial outgoing messages', () async {
    backend.logout();
    radio.state['group'] = {
      'name': 'Поход',
      'me': 0,
      'members': [
        {'i': 0, 'n': 'Лев'},
        {'i': 1, 'n': 'Аня'},
      ],
    };
    radio.state['msgs'] = <Object?>[
      {'id': 10, 'st': 'unknown', 'old': true, 'text': 'mid-tx-reboot'},
      {
        'id': 11,
        'st': 'tx_part',
        'g': true,
        'got': 1,
        'of': 3,
        'text': 'partial-group',
      },
    ];
    await backend.unlock('1234');
    radio.requests.clear();

    final unknownMsg = backend.allMessages.firstWhere(
      (m) => m.text == 'mid-tx-reboot',
    );
    final partialMsg = backend.allMessages.firstWhere(
      (m) => m.text == 'partial-group',
    );
    backend.retry(unknownMsg.id);
    await backend.refresh();
    expect(radio.requests.where((r) => r.$1 == '/api/send').single.$2, {
      'msg': 'mid-tx-reboot',
    });

    radio.requests.clear();
    backend.retry(partialMsg.id);
    await backend.refresh();
    expect(radio.requests.where((r) => r.$1 == '/api/send').single.$2, {
      'msg': 'partial-group',
      'group': '1',
    });
  });

  test(
    'nodeId 0 message is not duplicated after window jump and loadOlder',
    () async {
      backend.logout();
      final zero = <String, Object?>{'id': 0, 'st': 'rx', 'text': 'zero-msg'};
      radio.state['older'] = 0;
      radio.state['msgs'] = <Object?>[zero];
      await backend.unlock('1234');
      expect(backend.messages.single.nodeId, 0);

      // Queue one local message while offline so we also verify status-based retention.
      radio.state['e2ee'] = false;
      await backend.refresh();
      backend.send('queued-local');
      await backend.refresh();

      radio.state['older'] = 1;
      radio.state['msgs'] = <Object?>[
        for (var i = 1; i <= 32; i++) {'id': i, 'st': 'rx', 'text': 'm$i'},
      ];
      radio.customHistoryFirst = 0;
      radio.customHistoryPage = [zero];
      await backend.refresh();
      expect(backend.messages.where((m) => m.text == 'zero-msg'), isEmpty);
      expect(
        backend.messages.where((m) => m.text == 'queued-local'),
        hasLength(1),
      );

      expect(await backend.loadOlder(), isNull);
      expect(backend.messages.where((m) => m.text == 'zero-msg'), hasLength(1));
    },
  );

  test(
    'favorites survive local lock and clear on session close or epoch change',
    () async {
      final controller = AppController(radio: backend);
      addTearDown(controller.dispose);
      final msg = backend.messages.single;
      controller.toggleStar(msg);
      expect(controller.starredMessages, hasLength(1));

      // Local lock hides favorites while locked, then restores them on unlock.
      backend.lock();
      expect(controller.starredMessages, isEmpty);
      expect(await backend.unlock('1234'), isNull);
      expect(controller.starredMessages.map((m) => m.id), [msg.id]);

      // Logout clears favorites permanently.
      backend.logout();
      expect(await backend.unlock('1234'), isNull);
      expect(controller.starredMessages, isEmpty);

      // Fresh vault / epoch bump (e.g. different PIN) clears favorites too.
      controller.toggleStar(backend.messages.single);
      expect(controller.starredMessages, hasLength(1));
      backend.lock();
      expect(await backend.unlock('9999'), isNull);
      expect(controller.starredMessages, isEmpty);
    },
  );

  test('first snapshot messages after connect are marked old, later arrivals are timed', () async {
    backend.logout();
    radio.state['msgs'] = <Object?>[
      {'id': 1, 'st': 'rx', 'text': 'already-on-radio'},
    ];
    await backend.unlock('1234');
    expect(backend.messages.single.old, isTrue);

    radio.state['msgs'] = <Object?>[
      {'id': 1, 'st': 'rx', 'text': 'already-on-radio'},
      {'id': 2, 'st': 'rx', 'text': 'arrived-live'},
    ];
    await backend.refresh();
    expect(backend.messages.first.old, isTrue);
    expect(backend.messages.last.old, isFalse);
  });

  test('verifying a different peer key resets peerName and requests rename prompt', () async {
    final controller = AppController(radio: backend);
    addTearDown(controller.dispose);
    await controller.updateSettings(
      controller.settings.copyWith(
        peerName: 'Иван',
        verifiedKey: () => '1111-2222-3333-4444',
      ),
    );
    // Same key keeps name and does not prompt.
    await controller.setVerifiedKey('1111-2222-3333-4444');
    expect(controller.settings.peerName, 'Иван');
    expect(controller.shouldPromptPeerName, isFalse);

    // Revoking keeps name and does not prompt.
    await controller.setVerifiedKey(null);
    expect(controller.settings.peerName, 'Иван');
    expect(controller.shouldPromptPeerName, isFalse);

    // Restoring previous verified key then verifying a NEW key resets peerName.
    await controller.updateSettings(
      controller.settings.copyWith(verifiedKey: () => '1111-2222-3333-4444'),
    );
    await controller.setVerifiedKey('aaaa-bbbb-cccc-dddd');
    expect(controller.settings.verifiedKey, 'aaaa-bbbb-cccc-dddd');
    expect(controller.settings.peerName, 'Собеседник');
    expect(controller.shouldPromptPeerName, isTrue);
    expect(controller.consumePeerNamePrompt(), isTrue);
    expect(controller.shouldPromptPeerName, isFalse);
  });

  test('resumeLink and setWifiSettings follow firmware contract', () async {
    radio.state['resuming'] = true;
    radio.state['ssid'] = 'CL433-TEST';
    radio.state['wifi_idle'] = 0;
    await backend.refresh();
    expect(backend.node!.resuming, isTrue);
    expect(backend.node!.wifiSsid, 'CL433-TEST');
    expect(backend.node!.wifiIdleMinutes, 0);

    radio.requests.clear();
    expect(await backend.resumeLink(), isNull);
    expect(radio.requests.single.$1, '/api/pair');
    expect(radio.requests.single.$2, {'mode': 'resume'});

    radio.pairCode = 409;
    radio.pairBody = 'Нет сохранённой рации: выполните сопряжение';
    expect(
      await backend.resumeLink(),
      'Нет сохранённой рации: выполните сопряжение',
    );

    radio.requests.clear();
    expect(
      await backend.setWifiSettings(
        ssid: 'Mesh_1',
        password: '',
        idleMinutes: 30,
      ),
      isNull,
    );
    expect(radio.requests.single.$1, '/api/wifi');
    expect(radio.requests.single.$2, {
      'ssid': 'Mesh_1',
      'pass': '',
      'idle': '30',
    });

    radio.wifiCode = 400;
    radio.wifiBody = 'Пароль: от 12 до 32 латинских букв, цифр, - и _';
    expect(
      await backend.setWifiSettings(
        ssid: 'Mesh_1',
        password: 'short',
        idleMinutes: 15,
      ),
      'Пароль: от 12 до 32 латинских букв, цифр, - и _',
    );
  });
}
