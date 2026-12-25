import 'dart:async';
import 'dart:convert';

import 'package:cyber_link_app/app/app.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/field_codec.dart';
import 'package:cyber_link_app/core/backend/node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/features/groups/presentation/group_style.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

class _WidgetGroupTransport implements NodeTransport {
  @override
  bool get isDemo => false;

  final Map<String, Object?> state = <String, Object?>{
    'node': 1,
    'peer': 2,
    'vault': 'Armed',
    'e2ee': true,
    'pair': 5,
    'session': 1,
    'peer_fp': 'FP-1',
    'pod': 'Test',
    'mtu': 219,
    'tamper': 'OK',
    'callsign': '',
    'group': null,
    'invite': '',
    'msgs': <Object?>[],
  };

  final List<(String, Map<String, String>)> requests =
      <(String, Map<String, String>)>[];
  int groupCode = 200;
  String groupBody = 'OK';
  bool mutateOnGroupCommand = true;
  Future<NodeReply> Function(int before)? onHistory;

  @override
  Future<NodeReply> get(String path) async =>
      (code: 200, body: jsonEncode(state));

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    requests.add((path, Map<String, String>.of(fields)));
    if (path == '/api/history' && onHistory != null) {
      return onHistory!(int.parse(fields['before']!));
    }
    if (path == '/api/group') {
      if (groupCode == 200 && mutateOnGroupCommand) {
        final action = fields['do'];
        if (action == 'create') {
          state['group'] = {
            'name': fields['name'],
            'me': 0,
            'members': [
              {'i': 0, 'n': fields['me']},
            ],
          };
        } else if (action == 'invite' && state['group'] is Map) {
          final group = state['group']! as Map<String, Object?>;
          final members = List<Object?>.of(group['members']! as List<Object?>);
          members.add({'i': 2, 'n': fields['name'], 'in': false});
          group['members'] = members;
        } else if (action == 'remove' && state['group'] is Map) {
          final group = state['group']! as Map<String, Object?>;
          final idx = int.parse(fields['name']!);
          final members = List<Object?>.of(group['members']! as List<Object?>)
            ..removeWhere((m) => (m! as Map)['i'] == idx);
          group['members'] = members;
        } else if (action == 'leave') {
          state['group'] = null;
        } else if (action == 'accept') {
          final name = state['invite'] as String? ?? 'Поход';
          state['invite'] = '';
          state['group'] = {
            'name': name,
            'me': 2,
            'members': [
              {'i': 0, 'n': 'Лев', 's': 15},
              {'i': 1, 'n': 'Аня'},
              {'i': 2, 'n': 'Вера'},
            ],
          };
        } else if (action == 'decline') {
          state['invite'] = '';
        }
      }
      return (code: groupCode, body: groupBody);
    }
    if (path == '/api/send') {
      return (code: 202, body: 'Передано');
    }
    return (code: 200, body: 'OK');
  }
}

Future<AppController> _start(
  WidgetTester tester,
  _WidgetGroupTransport transport, {
  MethodChannel? background,
  Size size = const Size(400, 800),
  double textScale = 1.0,
}) async {
  tester.view.physicalSize = size;
  tester.view.devicePixelRatio = 1;
  tester.platformDispatcher.textScaleFactorTestValue = textScale;
  addTearDown(tester.view.resetPhysicalSize);
  addTearDown(tester.view.resetDevicePixelRatio);
  addTearDown(tester.platformDispatcher.clearTextScaleFactorTestValue);

  final controller = AppController(
    background: background,
    radio: RadioBackend(transport),
  );
  addTearDown(controller.dispose);
  await tester.pumpWidget(StealthMeshApp(controller: controller));
  await tester.pumpAndSettle();
  await tester.enterText(find.byType(TextField), '1234');
  await tester.tap(find.text('Войти'));
  await tester.pumpAndSettle();
  transport.requests.clear();
  return controller;
}

void main() {
  testWidgets('old firmware hides all group UI', (tester) async {
    final transport = _WidgetGroupTransport()
      ..state.remove('group')
      ..state['invite'] = 'Поход';
    await _start(tester, transport);

    expect(find.text('Создать группу'), findsNothing);
    expect(find.textContaining('Вас зовут в группу'), findsNothing);
    expect(find.textContaining('Группа '), findsNothing);
  });

  testWidgets(
    'create, invite, remove, leave send exact payloads and show creator warnings',
    (tester) async {
      final transport = _WidgetGroupTransport();
      await _start(tester, transport);

      // Create group.
      await tester.tap(find.text('Создать группу'));
      await tester.pumpAndSettle();
      final createFields = find.descendant(
        of: find.byType(AlertDialog),
        matching: find.byType(TextField),
      );
      await tester.enterText(createFields.at(0), 'Поход');
      await tester.enterText(createFields.at(1), 'Лев');
      await tester.pump();
      await tester.tap(find.widgetWithText(FilledButton, 'Создать'));
      await tester.pumpAndSettle();

      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'create',
        'name': 'Поход',
        'me': 'Лев',
      });
      expect(find.text('Группа Поход'), findsOneWidget);

      // Open group conversation and then members screen.
      await tester.tap(find.text('Группа Поход'));
      await tester.pumpAndSettle();
      await tester.tap(find.byTooltip('Участники'));
      await tester.pumpAndSettle();
      expect(find.text('Лев'), findsOneWidget);
      expect(find.text('это вы · создатель'), findsOneWidget);

      // Invite without pairing explains that pairing is required first.
      transport.state['e2ee'] = false;
      await tester.pump(const Duration(seconds: 1));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Пригласить'));
      await tester.pumpAndSettle();
      expect(
        find.textContaining('Сначала сопрягитесь с этой рацией'),
        findsOneWidget,
      );
      await tester.tap(find.text('Закрыть'));
      await tester.pumpAndSettle();

      // Invite when paired sends exact fields.
      transport.state['e2ee'] = true;
      await tester.pump(const Duration(seconds: 1));
      await tester.pumpAndSettle();
      transport.requests.clear();
      await tester.tap(find.text('Пригласить'));
      await tester.pumpAndSettle();
      await tester.enterText(
        find.descendant(
          of: find.byType(AlertDialog),
          matching: find.byType(TextField),
        ),
        'Аня',
      );
      await tester.pump();
      await tester.tap(
        find.descendant(
          of: find.byType(AlertDialog),
          matching: find.widgetWithText(FilledButton, 'Пригласить'),
        ),
      );
      await tester.pumpAndSettle();

      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'invite',
        'name': 'Аня',
      });
      expect(find.text('Аня'), findsOneWidget);
      expect(find.text('ждём подтверждения'), findsOneWidget);

      // Remove member asks for confirmation and sends do=remove&name=2.
      transport.requests.clear();
      await tester.tap(find.text('Исключить'));
      await tester.pumpAndSettle();
      expect(find.text('Исключить «Аня»?'), findsOneWidget);
      await tester.tap(find.widgetWithText(FilledButton, 'Исключить'));
      await tester.pumpAndSettle();

      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'remove',
        'name': '2',
      });
      expect(find.text('Аня'), findsNothing);

      // Creator leaving sees the specific creator warning and sends do=leave.
      transport.requests.clear();
      await tester.tap(find.text('Выйти из группы'));
      await tester.pumpAndSettle();
      expect(find.textContaining('останется без создателя'), findsOneWidget);
      expect(find.textContaining('менять ключ'), findsOneWidget);
      await tester.tap(find.widgetWithText(FilledButton, 'Выйти'));
      await tester.pumpAndSettle();

      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'leave',
      });
      expect(find.text('Создать группу'), findsOneWidget);
    },
  );

  testWidgets(
    'invite accept/decline send exact payloads; non-creator has no invite/remove',
    (tester) async {
      final transport = _WidgetGroupTransport()..state['invite'] = 'Отряд';
      await _start(tester, transport);

      expect(find.text('Вас зовут в группу «Отряд»'), findsOneWidget);
      await tester.tap(find.text('Отказаться'));
      await tester.pumpAndSettle();
      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'decline',
      });
      expect(find.text('Вас зовут в группу «Отряд»'), findsNothing);

      // New invite -> accept.
      transport.requests.clear();
      transport.state['invite'] = 'Поход';
      await tester.pump(const Duration(seconds: 1));
      await tester.pumpAndSettle();
      expect(find.text('Вас зовут в группу «Поход»'), findsOneWidget);
      await tester.tap(find.text('Вступить'));
      await tester.pumpAndSettle();
      expect(transport.requests.where((r) => r.$1 == '/api/group').single.$2, {
        'do': 'accept',
      });
      expect(find.text('Группа Поход'), findsOneWidget);

      // Non-creator members screen: no Invite, no Remove, yes Leave.
      await tester.tap(find.text('Группа Поход'));
      await tester.pumpAndSettle();
      await tester.tap(find.byTooltip('Участники'));
      await tester.pumpAndSettle();
      expect(find.text('создатель · слышали 15 с назад'), findsOneWidget);
      expect(find.text('ещё не слышали'), findsOneWidget);
      expect(find.text('это вы'), findsOneWidget);
      expect(find.text('Пригласить'), findsNothing);
      expect(find.text('Исключить'), findsNothing);
      expect(find.text('Выйти из группы'), findsOneWidget);
    },
  );

  testWidgets('409 refusal text from radio is shown verbatim to the user', (
    tester,
  ) async {
    final transport = _WidgetGroupTransport()
      ..groupCode = 409
      ..groupBody =
          'Сначала выключите режим позывного: ключ нельзя передать открыто';
    await _start(tester, transport);

    await tester.tap(find.text('Создать группу'));
    await tester.pumpAndSettle();
    final fields = find.descendant(
      of: find.byType(AlertDialog),
      matching: find.byType(TextField),
    );
    await tester.enterText(fields.at(0), 'Поход');
    await tester.enterText(fields.at(1), 'Лев');
    await tester.pump();
    await tester.tap(find.widgetWithText(FilledButton, 'Создать'));
    await tester.pumpAndSettle();

    expect(
      find.text(
        'Сначала выключите режим позывного: ключ нельзя передать открыто',
      ),
      findsOneWidget,
    );
  });

  testWidgets(
    'group bubbles, banners, semantics, retry on tx_fail and tx_part',
    (tester) async {
      final transport = _WidgetGroupTransport();
      transport.state['callsign'] = 'R1ABC';
      transport.state['group'] = {
        'name': 'Поход',
        'me': 0,
        'members': [
          {'i': 0, 'n': 'Лев'},
          {'i': 1, 'n': 'Аня'},
          {'i': 2, 'n': 'Борис'},
          {'i': 3, 'n': 'Вера'},
        ],
      };
      transport.state['msgs'] = [
        {'id': 1, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'Я на точке'},
        {
          'id': 2,
          'st': 'tx_part',
          'g': true,
          'got': 2,
          'of': 3,
          'text': 'Частично',
        },
        {'id': 3, 'st': 'tx_ack', 'g': true, 'got': 3, 'of': 3, 'text': 'Всем'},
        {
          'id': 4,
          'st': 'tx_fail',
          'g': true,
          'got': 0,
          'of': 3,
          'text': 'Упало',
        },
        {'id': 5, 'st': 'rx', 'text': 'Личное сообщение'},
      ];
      final controller = await _start(tester, transport);

      // Chat list shows author preview on group row and separate chats.
      expect(find.text('Группа Поход'), findsOneWidget);
      expect(find.textContaining('Личное сообщение'), findsOneWidget);

      await tester.tap(find.text('Группа Поход'));
      await tester.pumpAndSettle();

      // Open text banner is shown; unverified peer banner is hidden in group.
      expect(
        find.text('Открытый текст: сообщения может прочитать любой'),
        findsOneWidget,
      );
      expect(find.textContaining('Собеседник не проверен'), findsNothing);

      // Personal message is not visible in group chat.
      expect(find.text('Личное сообщение'), findsNothing);

      // Incoming author name with deterministic theme color.
      final authorFinder = find.text('Аня');
      expect(authorFinder, findsOneWidget);
      final authorText = tester.widget<Text>(authorFinder);
      final colors = Theme.of(tester.element(authorFinder)).colorScheme;
      expect(authorText.style?.color, groupAuthorColor('Аня', colors));

      // Outgoing counts: "2 из 3" and "дошло всем", no check icon in group bubbles.
      expect(find.text('2 из 3'), findsOneWidget);
      expect(find.text('дошло всем'), findsOneWidget);
      expect(find.byIcon(Icons.check), findsNothing);

      // Screen-reader semantics carry the full status text.
      final partialSemantics = tester.getSemantics(find.text('Частично'));
      expect(
        partialSemantics.label,
        contains('Дошло не всем: подтвердили 2 из 3'),
      );
      final ackSemantics = tester.getSemantics(find.text('Всем'));
      expect(ackSemantics.label, contains('Дошло всем: подтвердили 3 из 3'));

      // Long press on tx_part MUST offer retry and resend with group=1.
      transport.requests.clear();
      await tester.longPress(find.text('Частично'));
      await tester.pumpAndSettle();
      expect(find.text('Дошло не всем: подтвердили 2 из 3'), findsOneWidget);
      expect(find.text('Повторить отправку'), findsOneWidget);
      await tester.tap(find.text('Повторить отправку'));
      await tester.pumpAndSettle();
      expect(transport.requests.where((r) => r.$1 == '/api/send').single.$2, {
        'msg': 'Частично',
        'group': '1',
      });

      // Long press on tx_fail MUST offer retry and resend with group=1.
      transport.requests.clear();
      await tester.longPress(find.text('Упало'));
      await tester.pumpAndSettle();
      expect(find.text('Повторить отправку'), findsOneWidget);
      await tester.tap(find.text('Повторить отправку'));
      await tester.pumpAndSettle();
      expect(transport.requests.where((r) => r.$1 == '/api/send').single.$2, {
        'msg': 'Упало',
        'group': '1',
      });

      // Locking the app hides the open group chat immediately.
      controller.radio.lock();
      await tester.pumpAndSettle();
      expect(find.text('Я на точке', skipOffstage: false), findsNothing);
      expect(find.text('Войти'), findsOneWidget);
    },
  );

  testWidgets(
    'background notifications fire group_message with no text for group incoming',
    (tester) async {
      const channel = MethodChannel('test/group_background');
      final calls = <MethodCall>[];
      final messenger = tester.binding.defaultBinaryMessenger;
      messenger.setMockMethodCallHandler(channel, (call) async {
        calls.add(call);
        return true;
      });
      addTearDown(() => messenger.setMockMethodCallHandler(channel, null));

      final transport = _WidgetGroupTransport();
      transport.state['group'] = {
        'name': 'Поход',
        'me': 0,
        'members': [
          {'i': 0, 'n': 'Лев'},
          {'i': 1, 'n': 'Аня'},
        ],
      };
      final controller = await _start(tester, transport, background: channel);
      await controller.setNotifications(true);
      await tester.pumpAndSettle();

      // In foreground: no notification.
      transport.state['msgs'] = [
        {'id': 1, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'видимое'},
      ];
      await tester.pump(const Duration(seconds: 1));
      expect(calls.where((c) => c.method == 'group_message'), isEmpty);

      // In background: notifies without any text or arguments.
      controller.setPaused(true);
      transport.state['msgs'] = [
        {'id': 1, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'видимое'},
        {'id': 2, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'секрет группы'},
      ];
      await messenger.handlePlatformMessage(
        channel.name,
        channel.codec.encodeMethodCall(const MethodCall('poll')),
        (_) {},
      );
      await tester.pump();
      final groupCalls = calls
          .where((c) => c.method == 'group_message')
          .toList();
      expect(groupCalls, hasLength(1));
      expect(groupCalls.single.arguments, isNull);
    },
  );

  testWidgets(
    'group screens and dialogs render without overflow at 320px width and 200% font',
    (tester) async {
      final transport = _WidgetGroupTransport();
      transport.state['invite'] = 'Длинная';
      transport.state['group'] = {
        'name': 'Поход',
        'me': 0,
        'members': [
          {'i': 0, 'n': 'Лев'},
          {'i': 1, 'n': 'Аня', 'in': false, 's': 125},
        ],
      };
      transport.state['msgs'] = [
        {'id': 1, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'Привет всем'},
        {
          'id': 2,
          'st': 'tx_part',
          'g': true,
          'got': 1,
          'of': 2,
          'open': true,
          'text': '@TTL60 Проверка масштаба',
        },
      ];
      await _start(
        tester,
        transport,
        size: const Size(320, 640),
        textScale: 2.0,
      );
      expect(tester.takeException(), isNull);

      await tester.scrollUntilVisible(
        find.text('Группа Поход'),
        150,
        scrollable: find.byType(Scrollable).first,
      );
      await tester.ensureVisible(find.text('Группа Поход'));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Группа Поход'));
      await tester.pumpAndSettle();
      expect(tester.takeException(), isNull);

      await tester.tap(find.byTooltip('Участники'));
      await tester.pumpAndSettle();
      expect(tester.takeException(), isNull);

      await tester.scrollUntilVisible(
        find.text('Пригласить'),
        150,
        scrollable: find.byType(Scrollable).first,
      );
      await tester.ensureVisible(find.text('Пригласить'));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Пригласить'));
      await tester.pumpAndSettle();
      expect(tester.takeException(), isNull);
    },
  );

  testWidgets(
    'empty personal chat auto-loads older pages with progress indicator when 32 group messages fill window',
    (tester) async {
      final transport = _WidgetGroupTransport();
      transport.state['group'] = {
        'name': 'Поход',
        'me': 0,
        'members': [
          {'i': 0, 'n': 'Лев'},
          {'i': 1, 'n': 'Аня'},
        ],
      };
      transport.state['older'] = 5;
      transport.state['msgs'] = [
        for (var i = 1; i <= 32; i++)
          {'id': i, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': 'grp-$i'},
      ];
      final historyGate = Completer<NodeReply>();
      transport.onHistory = (_) => historyGate.future;
      await _start(tester, transport);

      expect(find.text('Есть более ранние сообщения'), findsOneWidget);
      await tester.tap(find.text('Собеседник'));
      await tester.pump();
      await tester.pump();
      expect(find.byType(CircularProgressIndicator), findsOneWidget);

      historyGate.complete((
        code: 200,
        body: jsonEncode({
          'first': 0,
          'msgs': [
            {'id': 1, 'st': 'rx', 'text': 'Личное из архива'},
          ],
        }),
      ));
      await tester.pumpAndSettle();
      expect(find.text('Личное из архива'), findsOneWidget);
      expect(find.byType(CircularProgressIndicator), findsNothing);
    },
  );

  testWidgets('group geo points appear on PointsScreen with author name', (
    tester,
  ) async {
    final transport = _WidgetGroupTransport();
    transport.state['group'] = {
      'name': 'Поход',
      'me': 0,
      'members': [
        {'i': 0, 'n': 'Лев'},
        {'i': 1, 'n': 'Иван'},
        {'i': 2, 'n': 'Аня'},
      ],
    };
    final geo = encodeGeo(const GeoPoint(43.23895, 76.88971, 5));
    transport.state['msgs'] = [
      {'id': 1, 'st': 'rx', 'g': true, 'who': 'Иван', 'text': '$geo Лагерь'},
      {'id': 2, 'st': 'rx', 'g': true, 'who': 'Аня', 'text': geo},
    ];
    await _start(tester, transport);

    await tester.tap(find.text('Группа Поход'));
    await tester.pumpAndSettle();
    await tester.tap(find.byTooltip('Координаты и полевые инструменты'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Точки и маршрут'));
    await tester.pumpAndSettle();

    expect(
      find.descendant(of: find.byType(ListTile), matching: find.text('Лагерь')),
      findsOneWidget,
    );
    expect(find.textContaining('от: Иван'), findsOneWidget);
    expect(find.text('Точка (Аня)'), findsOneWidget);
    expect(find.textContaining('от: Аня'), findsOneWidget);
  });

  testWidgets('group poll displays each member vote separately by name', (
    tester,
  ) async {
    final transport = _WidgetGroupTransport();
    transport.state['group'] = {
      'name': 'Поход',
      'me': 0,
      'members': [
        {'i': 0, 'n': 'Лев'},
        {'i': 1, 'n': 'Аня'},
        {'i': 2, 'n': 'Борис'},
      ],
    };
    final pollWire = encodePoll('Куда идём?', ['Север', 'Юг'])!;
    transport.state['msgs'] = [
      {'id': 1, 'st': 'tx_ack', 'g': true, 'got': 2, 'of': 2, 'text': pollWire},
      {
        'id': 2,
        'st': 'rx',
        'g': true,
        'who': 'Аня',
        'text': '@R1|Опрос: Куда идём?|$kVotePrefixСевер',
      },
      {
        'id': 3,
        'st': 'rx',
        'g': true,
        'who': 'Борис',
        'text': '@R1|Опрос: Куда идём?|$kVotePrefixЮг',
      },
    ];
    await _start(tester, transport);

    await tester.tap(find.text('Группа Поход'));
    await tester.pumpAndSettle();
    expect(find.text('Север · Аня'), findsOneWidget);
    expect(find.text('Юг · Борис'), findsOneWidget);
  });
}
