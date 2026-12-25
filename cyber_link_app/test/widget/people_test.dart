import 'package:cyber_link_app/app/app.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/features/contacts/presentation/find_screen.dart';
import 'package:cyber_link_app/shared/models/initials.dart';
import 'package:cyber_link_app/shared/models/node_state.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

late DemoNodeTransport radio;
late AppController controller;

Future<void> open(
  WidgetTester tester, {
  bool paired = true,
  String? nick = '',
}) async {
  tester.view.physicalSize = const Size(400, 900);
  tester.view.devicePixelRatio = 1;
  addTearDown(tester.view.reset);
  radio = DemoNodeTransport(
    vault: 'Locked',
    nick: nick,
    now: () => TestWidgetsFlutterBinding.instance.clock.now(),
  )..e2ee = paired;
  controller = AppController(radio: RadioBackend(radio));
  addTearDown(controller.dispose);
  await tester.pumpWidget(StealthMeshApp(controller: controller));
  await tester.pumpAndSettle();
  await tester.enterText(find.byType(TextField), '1234');
  await tester.tap(find.text('Войти'));
  await tester.pumpAndSettle();
}

Future<void> polls(WidgetTester tester, int count) async {
  for (var i = 0; i < count; i++) {
    await tester.pump(const Duration(seconds: 1));
  }
  await tester.pump(const Duration(milliseconds: 500));
}

void main() {
  test('people are read from the state of the radio', () {
    NodeState state(Map<String, Object?> more) =>
        NodeState.fromJson({'vault': 'Armed', 'node': 1, 'peer': 2, ...more});
    final s = state({
      'no': 17,
      'nick': 'Lev',
      'friend': {'no': 2, 'nick': 'Anya'},
      'find': {'no': 21, 'nick': 'Ira', 'hops': 3, 'st': 'found'},
      'call': {'no': 0, 'nick': 'Fedor'},
    });
    expect((s.number, s.nick, s.friend!.id), (17, 'Lev', '0002'));
    expect((s.search!.step, s.search!.hops), (SearchStep.found, 3));
    expect((s.caller!.nick, s.caller!.id), ('Fedor', ''));
    expect(s.withoutSecrets().friend, isNull);
    expect(state({}).nick, isNull);
    for (final bad in [
      5,
      'x',
      {'no': 2},
      {'no': -1, 'nick': 'a'},
      {'no': 2, 'nick': 'a', 'st': 'later'},
    ]) {
      expect(state({'find': bad}).search, isNull, reason: '$bad');
    }
    expect(validateNick('ABCDEFGHIJKLMn17'), isNull);
    expect(validateNick('ABCDEFGHIJKLMnop1'), isNotNull);
    expect(validateNick('Лев'), isNotNull);
    expect(validateNick('Lev 2'), isNotNull);
    expect((initialsFor('lev17'), initialsFor('1977')), ('L', '1'));
    expect(radioNumberOf(' #17 '), '17');
    expect(radioNumberOf('12345'), isNull);
    expect(radioNumberOf('17 км'), isNull);
  });

  testWidgets('a radio is found by its number and becomes the friend', (
    tester,
  ) async {
    await open(tester, nick: 'Lev');
    expect(find.text('Anya'), findsOneWidget); // the present friend
    await tester.tap(find.byTooltip('Поиск'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), '21');
    await tester.pumpAndSettle();
    await tester.tap(find.text('Найти рацию 0021'));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 500));
    expect(find.textContaining('Ищу рацию 0021'), findsOneWidget);
    await polls(tester, 2);
    expect(find.text('Ira'), findsOneWidget);
    expect(find.text('ID 0021 · напрямую'), findsOneWidget);
    await tester.tap(find.text('Связать'));
    await tester.pump();
    await polls(tester, 2);
    expect(find.text('Коды совпадают'), findsOneWidget);
    await tester.tap(find.text('Коды совпадают'));
    await tester.pump();
    await polls(tester, 2);
    expect(controller.peerName, 'Ira');
    tester.state<NavigatorState>(find.byType(Navigator).first).pop();
    await tester.pumpAndSettle();
    expect(find.text('Ira'), findsOneWidget);
    expect(find.text('Anya'), findsNothing);
  });

  testWidgets('nobody answers, and a call needs an own nick', (tester) async {
    await open(tester);
    Navigator.of(tester.element(find.byType(Scaffold).first))
        .pushNamed('/find', arguments: '99');
    await tester.pump();
    await polls(tester, 3);
    expect(find.textContaining('Рация 0099 не ответила'), findsOneWidget);
    await tester.enterText(find.byType(TextField), '17');
    await tester.tap(find.text('Найти'));
    await polls(tester, 1);
    expect(find.text('Это номер вашей рации'), findsOneWidget);
    await tester.enterText(find.byType(TextField), '2');
    await tester.tap(find.text('Найти'));
    await polls(tester, 6);
    await tester.tap(find.text('Связать'));
    await tester.pumpAndSettle();
    expect(find.text('Редактировать профиль'), findsOneWidget);
    await tester.enterText(find.byType(TextField).first, 'Lev');
    await tester.scrollUntilVisible(
      find.text('Сохранить'),
      200,
      scrollable: find.byType(Scrollable).first,
    );
    await tester.tap(find.text('Сохранить'));
    await tester.pumpAndSettle();
    expect(radio.nick, 'Lev');
    expect(controller.myName, 'Lev');
    expect(find.text('Связать'), findsOneWidget);
  });

  testWidgets('a request is shown and answered', (tester) async {
    await open(tester, paired: false, nick: 'Lev');
    radio.caller = (number: 7, nick: 'Fedor');
    await polls(tester, 1);
    expect(find.text('Fedor хочет связаться'), findsOneWidget);
    await tester.tap(find.text('Отклонить'));
    await polls(tester, 1);
    expect(find.text('Fedor хочет связаться'), findsNothing);
    radio.caller = (number: 7, nick: 'Fedor');
    await polls(tester, 1);
    await tester.tap(find.text('Принять'));
    await tester.pump();
    await polls(tester, 2);
    expect(find.text('Коды совпадают'), findsOneWidget);
  });

  testWidgets('the own name for the friend goes before his nick', (
    tester,
  ) async {
    await open(tester, nick: 'Lev');
    expect(controller.peerName, 'Anya');
    await tester.tap(find.byTooltip('Собеседник и ключ'));
    await tester.pumpAndSettle();
    expect(find.text('ID 0002'), findsOneWidget);
    Future<void> rename(String name) async {
      await tester.scrollUntilVisible(
        find.text('Изменить имя'),
        200,
        scrollable: find.byType(Scrollable).first,
      );
      await tester.tap(find.text('Изменить имя'));
      await tester.pumpAndSettle();
      await tester.enterText(find.byType(TextField), name);
      await tester.tap(find.text('Сохранить'));
      await tester.pumpAndSettle();
    }

    await rename('Анюта');
    expect(controller.peerName, 'Анюта');
    expect(find.text('ник Anya · ID 0002'), findsOneWidget);
    await rename('');
    expect(controller.peerName, 'Anya');
  });

  testWidgets('a radio with older firmware shows nothing of this', (
    tester,
  ) async {
    await open(tester, nick: null);
    expect(controller.peerName, 'Собеседник');
    await tester.tap(find.byTooltip('Поиск'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), '21');
    await tester.pumpAndSettle();
    expect(find.text('Найти рацию 0021'), findsNothing);
  });
}
