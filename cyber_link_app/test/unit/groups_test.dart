import 'dart:convert';
import 'dart:io';

import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:cyber_link_app/shared/models/node_state.dart';
import 'package:flutter_test/flutter_test.dart';

class _ScriptedGroupRadio implements NodeTransport {
  @override
  bool get isDemo => false;

  final Map<String, Object?> state = <String, Object?>{
    'node': 1,
    'peer': 2,
    'vault': 'Armed',
    'session': 1,
    'peer_fp': 'KEY-A',
    'e2ee': true,
    'pair': 5,
    'group': <String, Object?>{
      'name': 'Поход',
      'me': 0,
      'members': <Object?>[
        <String, Object?>{'i': 0, 'n': 'Лев'},
        <String, Object?>{'i': 1, 'n': 'Аня', 'in': true, 's': 12},
        <String, Object?>{'i': 2, 'n': 'Борис', 'in': false},
      ],
    },
    'invite': '',
    'msgs': <Object?>[],
  };

  bool down = false;
  bool getDown = false;
  bool loseSendReply = false;
  int sendCode = 202;
  String sendBody = 'Передано в эфир';
  int groupCode = 200;
  String groupBody = 'OK';
  List<Map<String, Object?>> historyPage = <Map<String, Object?>>[];
  int historyFirst = 0;

  final List<(String, Map<String, String>)> requests =
      <(String, Map<String, String>)>[];

  @override
  Future<NodeReply> get(String path) async {
    if (down || getDown) throw const SocketException('offline');
    return (code: 200, body: jsonEncode(state));
  }

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    if (down) throw const SocketException('offline');
    requests.add((path, Map<String, String>.of(fields)));
    if (path == '/api/send') {
      if (loseSendReply) throw const SocketException('lost reply');
      return (code: sendCode, body: sendBody);
    }
    if (path == '/api/group') {
      return (code: groupCode, body: groupBody);
    }
    if (path == '/api/history') {
      return (
        code: 200,
        body: jsonEncode(<String, Object?>{
          'first': historyFirst,
          'msgs': historyPage,
        }),
      );
    }
    return (code: 200, body: 'OK');
  }
}

void main() {
  group('group JSON parsing', () {
    Map<String, Object?> baseState() => <String, Object?>{
      'vault': 'Armed',
      'msgs': <Object?>[],
    };

    test('absent group field marks firmware as not supporting groups', () {
      final parsed = NodeState.fromJson({
        ...baseState(),
        'invite': 'Поход', // ignored when group field is absent
      });
      expect(parsed.groupSupported, isFalse);
      expect(parsed.group, isNull);
      expect(parsed.invite, isNull);
    });

    test(
      'null group marks firmware as supporting groups without active group',
      () {
        final parsed = NodeState.fromJson({
          ...baseState(),
          'group': null,
          'invite': 'Поход',
        });
        expect(parsed.groupSupported, isTrue);
        expect(parsed.group, isNull);
        expect(parsed.invite, 'Поход');

        final noInvite = NodeState.fromJson({
          ...baseState(),
          'group': null,
          'invite': '',
        });
        expect(noInvite.groupSupported, isTrue);
        expect(noInvite.group, isNull);
        expect(noInvite.invite, isNull);
      },
    );

    test('valid group and group messages parse all fields accurately', () {
      final parsed = NodeState.fromJson({
        ...baseState(),
        'group': {
          'name': 'Поход',
          'me': 0,
          'members': [
            {'i': 0, 'n': 'Лев'},
            {'i': 2, 'n': 'Аня', 'in': false, 's': 12},
            {'i': 5, 'n': 'Борис', 'in': true, 's': 0},
          ],
        },
        'invite': '',
        'msgs': [
          {'id': 1, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'Привет'},
          {
            'id': 2,
            'st': 'tx_part',
            'g': true,
            'got': 2,
            'of': 3,
            'text': 'Идём',
          },
          {
            'id': 3,
            'st': 'tx_ack',
            'g': true,
            'got': 3,
            'of': 3,
            'open': true,
            'text': 'Сбор',
          },
          {
            'id': 4,
            'st': 'tx_fail',
            'g': true,
            'got': 0,
            'of': 3,
            'text': 'Ау',
          },
        ],
      });

      expect(parsed.groupSupported, isTrue);
      final group = parsed.group!;
      expect(group.name, 'Поход');
      expect(group.me, 0);
      expect(group.isCreator, isTrue);
      expect(group.members, hasLength(3));
      expect(group.members[0].index, 0);
      expect(group.members[0].name, 'Лев');
      expect(group.members[0].confirmed, isNull);
      expect(group.members[0].lastSeenSeconds, isNull);
      expect(group.members[1].index, 2);
      expect(group.members[1].name, 'Аня');
      expect(group.members[1].confirmed, isFalse);
      expect(group.members[1].lastSeenSeconds, 12);
      expect(group.members[2].index, 5);
      expect(group.members[2].confirmed, isTrue);
      expect(group.members[2].lastSeenSeconds, 0);

      expect(parsed.messages, hasLength(4));
      expect(parsed.messages[0].group, isTrue);
      expect(parsed.messages[0].who, 'Аня');
      expect(parsed.messages[0].got, isNull);
      expect(parsed.messages[0].of, isNull);

      expect(parsed.messages[1].status, MessageStatus.partial);
      expect(parsed.messages[1].group, isTrue);
      expect(parsed.messages[1].got, 2);
      expect(parsed.messages[1].of, 3);

      expect(parsed.messages[2].status, MessageStatus.delivered);
      expect(parsed.messages[2].open, isTrue);
      expect(parsed.messages[2].got, 3);
      expect(parsed.messages[2].of, 3);

      expect(parsed.messages[3].status, MessageStatus.failed);
      expect(parsed.messages[3].got, 0);
      expect(parsed.messages[3].of, 3);
    });

    test('garbage and out-of-range group fields are ignored safely', () {
      for (final Object? badGroup in [
        123,
        'Поход',
        true,
        <Object?>[],
        {'name': '', 'me': 0, 'members': <Object?>[]},
        {'name': '   ', 'me': 0, 'members': <Object?>[]},
        {'name': 42, 'me': 0, 'members': <Object?>[]},
        {'name': 'Поход', 'me': -1, 'members': <Object?>[]},
        {'name': 'Поход', 'me': 8, 'members': <Object?>[]},
        {'name': 'Поход', 'me': '0', 'members': <Object?>[]},
        {'name': 'Поход', 'me': 1.5, 'members': <Object?>[]},
      ]) {
        final parsed = NodeState.fromJson({...baseState(), 'group': badGroup});
        expect(parsed.group, isNull, reason: 'bad group: $badGroup');
        expect(parsed.groupSupported, isFalse, reason: 'bad group: $badGroup');
      }

      final parsed = NodeState.fromJson({
        ...baseState(),
        'group': {
          'name': 'Поход',
          'me': 1,
          'members': [
            null,
            'str',
            {'i': -1, 'n': 'Минус'},
            {'i': 8, 'n': 'Восемь'},
            {'i': 1.5, 'n': 'Дробь'},
            {'i': '2', 'n': 'Строка'},
            {'i': 0, 'n': ''},
            {'i': 0, 'n': '   '},
            {'i': 0, 'n': 123},
            {'i': 0, 'n': 'Лев', 'in': 'false', 's': -5},
            {'i': 0, 'n': 'Дубль', 'in': true, 's': 10},
            {'i': 1, 'n': 'Аня', 'in': 1, 's': 1.5},
            {'i': 7, 'n': 'Край', 's': '12'},
          ],
        },
        'invite': 99,
        'msgs': [
          {'id': 1, 'st': 'tx_part', 'g': true, 'got': 4, 'of': 3, 'text': 'a'},
          {'id': 2, 'st': 'tx_part', 'g': true, 'got': 1, 'of': 8, 'text': 'b'},
          {'id': 3, 'st': 'tx_part', 'g': true, 'got': 0, 'of': 0, 'text': 'c'},
          {
            'id': 4,
            'st': 'tx_part',
            'g': true,
            'got': -1,
            'of': 2,
            'text': 'd',
          },
          {
            'id': 5,
            'st': 'tx_part',
            'g': true,
            'got': '1',
            'of': 2,
            'text': 'e',
          },
          {'id': 6, 'st': 'tx_ack', 'g': false, 'got': 1, 'of': 2, 'text': 'f'},
          {'id': 7, 'st': 'rx', 'g': true, 'who': '   ', 'text': 'g'},
          {'id': 8, 'st': 'rx', 'g': 'true', 'who': 'Лев', 'text': 'h'},
          {'id': 9, 'st': 'tx_ack', 'g': true, 'who': 'Лев', 'text': 'i'},
          {'id': 10, 'st': 'sos', 'g': true, 'who': 'Лев', 'text': 'SOS'},
        ],
      });

      final group = parsed.group!;
      expect(group.isCreator, isFalse);
      expect(group.members.map((m) => (m.index, m.name)), [
        (0, 'Лев'),
        (1, 'Аня'),
        (7, 'Край'),
      ]);
      expect(group.members[0].confirmed, isNull);
      expect(group.members[0].lastSeenSeconds, isNull);
      expect(group.members[1].confirmed, isNull);
      expect(group.members[1].lastSeenSeconds, isNull);
      expect(group.members[2].lastSeenSeconds, isNull);
      expect(parsed.invite, isNull);

      for (var idx = 0; idx < 6; idx++) {
        expect(parsed.messages[idx].got, isNull, reason: 'msg $idx');
        expect(parsed.messages[idx].of, isNull, reason: 'msg $idx');
      }
      expect(parsed.messages[6].who, isNull);
      expect(parsed.messages[7].group, isFalse);
      expect(parsed.messages[7].who, isNull);
      expect(parsed.messages[8].who, isNull);
      expect(parsed.messages[9].beacon, isTrue);
      expect(parsed.messages[9].group, isFalse);
    });

    test('validateGroupName enforces UTF-8 byte limit and forbidden chars', () {
      expect(validateGroupName('Поход'), isNull);
      expect(validateGroupName('АБВГДЕЖЗ'), isNull); // 16 UTF-8 bytes
      expect(validateGroupName('0123456789abcdef'), isNull); // 16 ASCII bytes
      expect(validateGroupName('АБВГДЕЖЗИ'), isNotNull); // 18 UTF-8 bytes
      expect(validateGroupName('0123456789abcdefg'), isNotNull); // 17 bytes
      expect(validateGroupName(''), isNotNull);
      expect(validateGroupName('   '), isNotNull);
      expect(validateGroupName('a"b'), isNotNull);
      expect(validateGroupName(r'a\b'), isNotNull);
      expect(validateGroupName('a\nb'), isNotNull);
      expect(validateGroupName('a\x00b'), isNotNull);
    });
  });

  group('RadioBackend group behavior', () {
    late _ScriptedGroupRadio radio;
    late RadioBackend backend;

    Future<void> open() async {
      radio = _ScriptedGroupRadio();
      backend = RadioBackend(radio);
      await backend.refresh();
      expect(await backend.unlock('1234'), isNull);
      radio.requests.clear();
    }

    test(
      'personal and group messages and unread counts stay completely separate',
      () async {
        await open();
        radio.state['msgs'] = <Object?>[
          {'id': 1, 'st': 'rx', 'text': 'личное 1'},
          {'id': 2, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'в группу 1'},
          {
            'id': 3,
            'st': 'rx',
            'g': true,
            'who': 'Борис',
            'text': 'в группу 2',
          },
        ];
        await backend.refresh();

        expect(backend.messages.map((m) => m.text), ['личное 1']);
        expect(backend.groupMessages.map((m) => (m.who, m.text)), [
          ('Аня', 'в группу 1'),
          ('Борис', 'в группу 2'),
        ]);
        expect(backend.unreadCount, 1);
        expect(backend.groupUnreadCount, 2);
        expect(backend.totalUnreadCount, 3);

        backend.markRead(group: true);
        expect(backend.unreadCount, 1);
        expect(backend.groupUnreadCount, 0);
        expect(backend.totalUnreadCount, 1);

        backend.markRead(group: false);
        expect(backend.unreadCount, 0);
        expect(backend.totalUnreadCount, 0);
      },
    );

    test('the same text can go to the person and to the group', () async {
      await open();
      radio.down = true;
      backend
        ..send('принял')
        ..send('принял', group: true)
        ..send('принял', group: true); // a double tap
      expect(backend.messages, hasLength(1));
      expect(backend.groupMessages, hasLength(1));
    });

    test('mixed queue preserves order and sends each message with its exact target', () async {
      await open();
      radio.down = true;
      backend
        ..send('личное 1')
        ..send('групповое 1', group: true)
        ..send('личное 2')
        ..send('групповое 2', group: true);
      await backend.refresh();
      radio.down = false;

      final delivered = <Map<String, Object?>>[];
      var nextId = 1;
      for (var step = 0; step < 4; step++) {
        await backend.refresh();
        final lastReq = radio.requests.last;
        expect(lastReq.$1, '/api/send');
        final isGroup = lastReq.$2.containsKey('group');
        delivered.add({
          'id': nextId++,
          'st': 'tx_wait',
          if (isGroup) 'g': true,
          if (isGroup) 'got': 0,
          if (isGroup) 'of': 2,
          'text': lastReq.$2['msg'],
        });
        radio.state['msgs'] = [
          for (final m in delivered) Map<String, Object?>.of(m),
        ];
        await backend.refresh();
        // While tx_wait is active, nothing else may be sent.
        final countWhileWaiting = radio.requests.length;
        await backend.refresh();
        expect(radio.requests.length, countWhileWaiting);

        delivered.last['st'] = 'tx_ack';
        if (isGroup) delivered.last['got'] = 2;
        radio.state['msgs'] = [
          for (final m in delivered) Map<String, Object?>.of(m),
        ];
      }
      await backend.refresh();

      final sendReqs = [
        for (final r in radio.requests)
          if (r.$1 == '/api/send') r.$2,
      ];
      expect(sendReqs, [
        {'msg': 'личное 1'},
        {'msg': 'групповое 1', 'group': '1'},
        {'msg': 'личное 2'},
        {'msg': 'групповое 2', 'group': '1'},
      ]);
      expect(backend.messages.map((m) => m.text), ['личное 1', 'личное 2']);
      expect(backend.groupMessages.map((m) => m.text), [
        'групповое 1',
        'групповое 2',
      ]);
    });

    test(
      'retry keeps group vs personal target and clears old counts',
      () async {
        await open();
        backend.send('повтор группы', group: true);
        await backend.refresh();
        radio.state['msgs'] = [
          {
            'id': 1,
            'st': 'tx_fail',
            'g': true,
            'got': 0,
            'of': 2,
            'text': 'повтор группы',
          },
        ];
        await backend.refresh();
        expect(backend.groupMessages.single.status, MessageStatus.failed);

        radio.requests.clear();
        backend.retry(backend.groupMessages.single.id);
        await backend.refresh();
        expect(radio.requests, hasLength(1));
        expect(radio.requests.single.$1, '/api/send');
        expect(radio.requests.single.$2, {
          'msg': 'повтор группы',
          'group': '1',
        });
      },
    );

    test(
      'queued group message never leaks into a new or changed group',
      () async {
        await open();
        radio.down = true;
        backend.send('только в Поход', group: true);
        await backend.refresh();

        // Group changes name while offline.
        radio.down = false;
        radio.state['group'] = {
          'name': 'Отряд',
          'me': 0,
          'members': [
            {'i': 0, 'n': 'Лев'},
            {'i': 1, 'n': 'Аня'},
          ],
        };
        await backend.refresh();
        await backend.refresh();
        expect(radio.requests.where((r) => r.$1 == '/api/send'), isEmpty);
        expect(backend.groupMessages.single.status, MessageStatus.failed);
        expect(backend.groupMessages.single.error, isNotNull);

        // Same name, different member slot (`me`) also cancels queued messages.
        radio.down = true;
        backend.send('как создатель', group: true);
        await backend.refresh();
        radio.down = false;
        radio.state['group'] = {
          'name': 'Отряд',
          'me': 2,
          'members': [
            {'i': 0, 'n': 'Лев'},
            {'i': 2, 'n': 'Аня'},
          ],
        };
        await backend.refresh();
        await backend.refresh();
        expect(radio.requests.where((r) => r.$1 == '/api/send'), isEmpty);
        expect(backend.groupMessages.last.status, MessageStatus.failed);

        // Group disappears -> queued message fails and does not send when a new group appears.
        radio.down = true;
        backend.send('перед выходом', group: true);
        await backend.refresh();
        radio.down = false;
        radio.state['group'] = null;
        await backend.refresh();
        expect(backend.groupMessages.last.status, MessageStatus.failed);
        radio.state['group'] = {
          'name': 'Новая',
          'me': 0,
          'members': [
            {'i': 0, 'n': 'Лев'},
            {'i': 1, 'n': 'Аня'},
          ],
        };
        await backend.refresh();
        expect(radio.requests.where((r) => r.$1 == '/api/send'), isEmpty);

        // A fresh message written to the new group does go through.
        backend.send('в Новую', group: true);
        await backend.refresh();
        expect(radio.requests.where((r) => r.$1 == '/api/send').single.$2, {
          'msg': 'в Новую',
          'group': '1',
        });
      },
    );

    test('tx_wait -> tx_part (2 of 3) -> tx_ack (3 of 3) updates one message without duplicates', () async {
      await open();
      backend.send('сбор на перевале', group: true);
      await backend.refresh();
      final localId = backend.groupMessages.single.id;

      radio.state['msgs'] = [
        {
          'id': 10,
          'st': 'tx_wait',
          'g': true,
          'got': 0,
          'of': 3,
          'text': 'сбор на перевале',
        },
      ];
      await backend.refresh();
      expect(backend.groupMessages, hasLength(1));
      expect(backend.groupMessages.single.id, localId);
      expect(backend.groupMessages.single.status, MessageStatus.transmitting);
      expect(backend.groupMessages.single.got, 0);
      expect(backend.groupMessages.single.of, 3);

      radio.state['msgs'] = [
        {
          'id': 10,
          'st': 'tx_wait',
          'g': true,
          'got': 1,
          'of': 3,
          'text': 'сбор на перевале',
        },
      ];
      await backend.refresh();
      expect(backend.groupMessages, hasLength(1));
      expect(backend.groupMessages.single.got, 1);

      radio.state['msgs'] = [
        {
          'id': 10,
          'st': 'tx_part',
          'g': true,
          'got': 2,
          'of': 3,
          'text': 'сбор на перевале',
        },
      ];
      await backend.refresh();
      expect(backend.groupMessages, hasLength(1));
      expect(backend.groupMessages.single.id, localId);
      expect(backend.groupMessages.single.status, MessageStatus.partial);
      expect(backend.groupMessages.single.got, 2);
      expect(backend.groupMessages.single.of, 3);

      // Late confirmation upgrades tx_part -> tx_ack on the same message.
      radio.state['msgs'] = [
        {
          'id': 10,
          'st': 'tx_ack',
          'g': true,
          'got': 3,
          'of': 3,
          'text': 'сбор на перевале',
        },
      ];
      await backend.refresh();
      expect(backend.groupMessages, hasLength(1));
      expect(backend.groupMessages.single.id, localId);
      expect(backend.groupMessages.single.status, MessageStatus.delivered);
      expect(backend.groupMessages.single.got, 3);
      expect(backend.groupMessages.single.of, 3);

      // Calling retry on tx_part resends to the group and clears old counts.
      radio.state['msgs'] = [
        {
          'id': 10,
          'st': 'tx_part',
          'g': true,
          'got': 2,
          'of': 3,
          'text': 'сбор на перевале',
        },
      ];
      await backend.refresh();
      radio.requests.clear();
      backend.retry(localId);
      await backend.refresh();
      expect(radio.requests.where((r) => r.$1 == '/api/send').single.$2, {
        'msg': 'сбор на перевале',
        'group': '1',
      });
      expect(backend.groupMessages.single.got, isNull);
      expect(backend.groupMessages.single.of, isNull);
    });

    test('loadOlderFor loads up to 3 pages until empty chat gets messages', () async {
      await open();
      backend.logout();
      radio.state['older'] = 60;
      radio.state['msgs'] = [
        for (var i = 1; i <= 32; i++)
          {'id': i, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'g-$i'},
      ];
      await backend.unlock('1234');
      expect(backend.messages, isEmpty);
      expect(backend.groupMessages, hasLength(32));

      // First page still has only group messages; second page has a personal one.
      var pageCalls = 0;
      final paged = _PagedHistoryTransport(
        state: radio.state,
        onHistory: (before) {
          pageCalls++;
          if (pageCalls == 1) {
            return (
              first: 30,
              msgs: [
                {
                  'id': 40,
                  'st': 'rx',
                  'g': true,
                  'who': 'Аня',
                  'text': 'old-g',
                },
              ],
            );
          }
          return (
            first: 10,
            msgs: [
              {'id': 11, 'st': 'rx', 'text': 'old-personal'},
            ],
          );
        },
      );
      final pagedBackend = RadioBackend(paged);
      await pagedBackend.refresh();
      expect(await pagedBackend.unlock('1234'), isNull);
      expect(await pagedBackend.loadOlderFor(group: false), isNull);
      expect(pageCalls, 2);
      expect(pagedBackend.messages.map((m) => m.text), ['old-personal']);

      // Stops after 3 pages even when history still has more group-only pages.
      var capCalls = 0;
      final capped = _PagedHistoryTransport(
        state: {...radio.state, 'older': 200},
        onHistory: (before) {
          capCalls++;
          return (
            first: before - 32,
            msgs: [
              {
                'id': before,
                'st': 'rx',
                'g': true,
                'who': 'Аня',
                'text': 'g$before',
              },
            ],
          );
        },
      );
      final cappedBackend = RadioBackend(capped);
      await cappedBackend.refresh();
      expect(await cappedBackend.unlock('1234'), isNull);
      expect(await cappedBackend.loadOlderFor(group: false), isNull);
      expect(capCalls, 3);
      expect(cappedBackend.messages, isEmpty);
      expect(cappedBackend.hasOlder, isTrue);
    });

    test(
      'loadOlder splits history page across personal and group chats in order',
      () async {
        await open();
        backend.logout();
        radio.state['older'] = 4;
        radio.state['msgs'] = [
          {'id': 5, 'st': 'rx', 'text': 'p-new'},
          {'id': 6, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'g-new'},
        ];
        await backend.unlock('1234');
        expect(backend.hasOlder, isTrue);

        radio.historyFirst = 0;
        radio.historyPage = [
          {'id': 1, 'st': 'rx', 'text': 'p-1'},
          {'id': 2, 'st': 'rx', 'g': true, 'who': 'Лев', 'text': 'g-1'},
          {
            'id': 3,
            'st': 'tx_part',
            'g': true,
            'got': 1,
            'of': 2,
            'text': 'g-2',
          },
          {'id': 4, 'st': 'tx_ack', 'text': 'p-2'},
        ];
        expect(await backend.loadOlder(), isNull);
        expect(backend.hasOlder, isFalse);

        expect(backend.messages.map((m) => m.text), ['p-1', 'p-2', 'p-new']);
        expect(backend.groupMessages.map((m) => m.text), [
          'g-1',
          'g-2',
          'g-new',
        ]);
        expect(backend.groupMessages[0].who, 'Лев');
        expect(backend.groupMessages[0].old, isTrue);
        expect(backend.groupMessages[1].status, MessageStatus.partial);
        expect(backend.groupMessages[1].got, 1);
        expect(backend.groupMessages[1].of, 2);
      },
    );

    test(
      'identical text in personal and group chats never collides during merge',
      () async {
        await open();
        // Lose the reply on personal send while a group message with identical text arrives.
        radio.loseSendReply = true;
        backend.send('Привет');
        await backend.refresh();
        radio.loseSendReply = false;

        radio.state['msgs'] = [
          {
            'id': 1,
            'st': 'tx_ack',
            'g': true,
            'got': 2,
            'of': 2,
            'text': 'Привет',
          },
          {'id': 2, 'st': 'tx_ack', 'text': 'Привет'},
        ];
        await backend.refresh();

        expect(backend.messages, hasLength(1));
        expect(backend.messages.single.nodeId, 2);
        expect(backend.messages.single.status, MessageStatus.delivered);
        expect(backend.messages.single.group, isFalse);

        expect(backend.groupMessages, hasLength(1));
        expect(backend.groupMessages.single.nodeId, 1);
        expect(backend.groupMessages.single.got, 2);
        expect(backend.groupMessages.single.of, 2);
        expect(backend.groupMessages.single.group, isTrue);

        // Now send the same text to the group as well; both stay distinct.
        backend.send('Привет', group: true);
        await backend.refresh();
        radio.state['msgs'] = [
          {
            'id': 1,
            'st': 'tx_ack',
            'g': true,
            'got': 2,
            'of': 2,
            'text': 'Привет',
          },
          {'id': 2, 'st': 'tx_ack', 'text': 'Привет'},
          {
            'id': 2, // same id as personal message, different chat
            'st': 'tx_part',
            'g': true,
            'got': 1,
            'of': 2,
            'text': 'Привет',
          },
        ];
        await backend.refresh();
        expect(backend.messages, hasLength(1));
        expect(backend.groupMessages, hasLength(2));
        expect(backend.groupMessages.last.status, MessageStatus.partial);
      },
    );

    test('lockRadio, logout, zeroize, and radio reboot erase group messages and metadata', () async {
      Future<void> seed() async {
        await open();
        radio.state['invite'] = 'Секрет';
        radio.state['msgs'] = [
          {'id': 1, 'st': 'rx', 'text': 'личное'},
          {'id': 2, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'групповое'},
        ];
        await backend.refresh();
        expect(backend.messages, hasLength(1));
        expect(backend.groupMessages, hasLength(1));
        expect(backend.groupUnreadCount, 1);
        expect(backend.node?.group, isNotNull);
      }

      void expectWiped() {
        expect(backend.session, SessionState.closed);
        expect(backend.messages, isEmpty);
        expect(backend.groupMessages, isEmpty);
        expect(backend.allMessages, isEmpty);
        expect(backend.unreadCount, 0);
        expect(backend.groupUnreadCount, 0);
        expect(backend.node?.messages ?? const [], isEmpty);
        expect(backend.node?.group, isNull);
        expect(backend.node?.invite, isNull);
      }

      await seed();
      backend.logout();
      expectWiped();

      await seed();
      radio.getDown = true;
      expect(await backend.lockRadio(), isNull);
      radio.getDown = false;
      expectWiped();

      await seed();
      await backend.zeroize();
      expectWiped();

      await seed();
      radio.state['vault'] = 'Locked';
      await backend.refresh();
      expectWiped();
    });
  });

  group('DemoNodeTransport group behavior', () {
    test('create + invite builds 3-member group with got/of, replies, partial delivery, invites, and refusals', () async {
      final demo = DemoNodeTransport(vault: 'Locked')..e2ee = true;
      final backend = RadioBackend(demo);
      await backend.refresh();
      expect(await backend.unlock('1234'), isNull);

      // Refusal: invite before create.
      expect(await backend.inviteToGroup('Аня'), contains('Сначала создайте'));
      // Refusal: leave when not in group.
      expect(await backend.leaveGroup(), contains('Группы нет'));
      // Refusal: accept when no invite.
      expect(
        await backend.answerInvite(accept: true),
        contains('Приглашения нет'),
      );

      // Create group + invite 2 members -> 3 participants.
      expect(await backend.createGroup('Поход', 'Лев'), isNull);
      expect(backend.node!.group!.name, 'Поход');
      expect(backend.node!.group!.members, hasLength(1));

      // Sending while alone fails with firmware message.
      backend.send('Эй', group: true);
      await backend.refresh();
      expect(backend.groupMessages.single.status, MessageStatus.failed);
      expect(
        backend.groupMessages.single.error,
        contains('В группе пока никого'),
      );

      // Invite while unpaired fails with firmware message.
      demo.e2ee = false;
      expect(
        await backend.inviteToGroup('Аня'),
        contains('Сначала сопрягитесь'),
      );
      demo.e2ee = true;

      expect(await backend.inviteToGroup('Аня'), isNull);
      expect(await backend.inviteToGroup('Борис'), isNull);
      expect(backend.node!.group!.members, hasLength(3));
      expect(backend.node!.group!.members[1].confirmed, isTrue);
      expect(backend.node!.group!.members[2].confirmed, isFalse);
      await backend.refresh();
      expect(backend.node!.group!.members[2].confirmed, isTrue);

      // Send group message -> got grows 0 -> 1 -> 2 (tx_ack) + member reply.
      backend.send('Всем привет', group: true);
      await backend.refresh();
      await backend.refresh();
      await backend.refresh();
      await backend.refresh();
      final sent = backend.groupMessages.firstWhere(
        (m) => m.text == 'Всем привет',
      );
      expect(sent.status, MessageStatus.delivered);
      expect(sent.got, 2);
      expect(sent.of, 2);
      expect(
        backend.groupMessages.any((m) => m.incoming && m.who == 'Аня'),
        isTrue,
      );

      // Partial delivery when only 1 of 2 members answers.
      demo.groupReachableCount = 1;
      backend.send('Проверка', group: true);
      for (var i = 0; i < 5; i++) {
        await backend.refresh();
      }
      final partial = backend.groupMessages.firstWhere(
        (m) => m.text == 'Проверка',
      );
      expect(partial.status, MessageStatus.partial);
      expect(partial.got, 1);
      expect(partial.of, 2);
      demo.groupReachableCount = null;

      // Remove member 2 and leave group.
      expect(await backend.removeFromGroup(2), isNull);
      expect(backend.node!.group!.members, hasLength(2));
      expect(await backend.leaveGroup(), isNull);
      expect(backend.node!.group, isNull);

      // Invite flow: offerInvite -> decline, then offerInvite -> accept as non-creator.
      demo.offerInvite('Отряд');
      await backend.refresh();
      expect(backend.node!.invite, 'Отряд');
      expect(await backend.answerInvite(accept: false), isNull);
      expect(backend.node!.invite, isNull);
      expect(backend.node!.group, isNull);

      demo.offerInvite('Отряд');
      await backend.refresh();
      expect(await backend.answerInvite(accept: true), isNull);
      expect(backend.node!.group!.name, 'Отряд');
      expect(backend.node!.group!.isCreator, isFalse);
      expect(backend.node!.group!.members, hasLength(3));
      expect(
        await backend.inviteToGroup('Вера'),
        contains('Приглашает только создатель'),
      );
      expect(
        await backend.removeFromGroup(1),
        contains('Исключает только создатель'),
      );
    });
  });
}

class _PagedHistoryTransport implements NodeTransport {
  _PagedHistoryTransport({required this.state, required this.onHistory});

  final Map<String, Object?> state;
  final ({int first, List<Map<String, Object?>> msgs}) Function(int before)
  onHistory;

  @override
  bool get isDemo => false;

  @override
  Future<NodeReply> get(String path) async =>
      (code: 200, body: jsonEncode(state));

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    if (path == '/api/history') {
      final page = onHistory(int.parse(fields['before']!));
      return (
        code: 200,
        body: jsonEncode({'first': page.first, 'msgs': page.msgs}),
      );
    }
    return (code: 200, body: 'OK');
  }
}
