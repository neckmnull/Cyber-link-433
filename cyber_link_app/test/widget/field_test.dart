import 'package:cyber_link_app/app/app.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/field_codec.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/backend/wire_codec.dart';
import 'package:cyber_link_app/features/field/presentation/compass_card.dart';
import 'package:cyber_link_app/features/field/presentation/map_view.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

const _sirius = GeoPoint(43.4045, 39.956, 5);
const _polyana = GeoPoint(43.6797, 40.2058, 8);

late DemoNodeTransport _radio;

Future<AppController> _open(WidgetTester tester) async {
  tester.view.physicalSize = const Size(400, 2600);
  tester.view.devicePixelRatio = 1;
  addTearDown(tester.view.reset);
  _radio = DemoNodeTransport(
    vault: 'Locked',
    now: () => TestWidgetsFlutterBinding.instance.clock.now(),
  )..e2ee = true;
  final controller = AppController(
    radio: RadioBackend(_radio),
    stand: _radio,
    locate: () async => _sirius,
  );
  addTearDown(controller.dispose);
  await tester.pumpWidget(StealthMeshApp(controller: controller));
  await tester.pumpAndSettle();
  await tester.enterText(find.byType(TextField), '1234');
  await tester.tap(find.text('Войти'));
  await tester.pumpAndSettle();
  return controller;
}

Future<void> _tab(WidgetTester tester, String name) async {
  await tester.tap(find.text(name).last);
  await tester.pumpAndSettle();
}

Future<void> _poll(WidgetTester tester, [int times = 1]) async {
  for (var i = 0; i < times; i++) {
    await tester.pump(const Duration(seconds: 1));
  }
  await tester.pump();
}

/// The compass of the phone: what it says and whether it is on.
({List<double> listened, void Function(double) turn}) _phone(
  WidgetTester tester,
) {
  final listened = <double>[];
  MockStreamHandlerEventSink? sink;
  final messenger = tester.binding.defaultBinaryMessenger;
  messenger.setMockStreamHandler(
    const EventChannel('cyberlink/compass'),
    MockStreamHandler.inline(
      onListen: (_, events) {
        listened.add(1);
        sink = events;
      },
      onCancel: (_) {
        listened.add(0);
        sink = null;
      },
    ),
  );
  messenger.setMockMethodCallHandler(
    const MethodChannel('cyberlink/phone'),
    (call) async => switch (call.method) {
      'declination' => 8.0,
      _ => null,
    },
  );
  return (
    listened: listened,
    turn: (heading) => sink!.success({'heading': heading, 'error': 4.0}),
  );
}

CompassDial _dial(WidgetTester tester) =>
    tester.widget<CompassDial>(find.byType(CompassDial).first);

void main() {
  testWidgets('the compass turns, corrects north and shows the friend', (
    tester,
  ) async {
    final phone = _phone(tester);
    await _open(tester);
    _radio.receive(encodeGeo(_polyana));
    await _poll(tester);
    await _tab(tester, 'Местность');
    expect(find.text('Компас'), findsOneWidget);
    expect(_dial(tester).heading, isNull);
    expect(_dial(tester).bearing, isNull);

    await tester.tap(find.text('Включить компас'));
    await tester.pumpAndSettle();
    phone.turn(90);
    await tester.pumpAndSettle();
    expect(_dial(tester).heading, 90);
    expect(find.textContaining('от магнитного севера'), findsOneWidget);

    await tester.tap(find.text('Моя точка'));
    await tester.pumpAndSettle();
    phone.turn(90);
    await tester.pumpAndSettle();
    expect(_dial(tester).heading, 98);
    expect(find.textContaining('Курс 98° (В)'), findsOneWidget);
    expect(_dial(tester).bearing, closeTo(33, 1));
    expect(find.textContaining('36,6 км'), findsOneWidget);

    // Scrolled away the compass still serves the cards below.
    tester.view.physicalSize = const Size(400, 500);
    await tester.pumpAndSettle();
    await tester.scrollUntilVisible(find.text('Точки и маршрут'), 300);
    await tester.pumpAndSettle();
    expect(phone.listened, [1]);
    tester.view.physicalSize = const Size(400, 2600);
    await tester.pumpAndSettle();

    // Another tab: nobody looks, the sensor rests.
    await _tab(tester, 'Чаты');
    expect(phone.listened, [1, 0]);
    await _tab(tester, 'Местность');
    expect(phone.listened, [1, 0, 1]);
    await tester.tap(find.text('Выключить компас'));
    await tester.pumpAndSettle();
    expect(phone.listened, [1, 0, 1, 0]);
    expect(_dial(tester).heading, isNull);
  });

  testWidgets('leaving the tab with the compass on does not freeze TalkBack', (
    tester,
  ) async {
    final semantics = tester.ensureSemantics();
    final phone = _phone(tester);
    final controller = await _open(tester);
    await controller.updateSettings(
      controller.settings.copyWith(advanced: true),
    );
    tester.view.physicalSize = const Size(400, 800);
    _radio.receive('На связи');
    await _poll(tester);
    await _tab(tester, 'Местность');
    await tester.scrollUntilVisible(find.text('Искать на слух'), 300);
    await tester.scrollUntilVisible(find.text('Включить компас'), -300);
    await tester.pumpAndSettle();
    await tester.tap(find.text('Включить компас'));
    await tester.pumpAndSettle();
    phone.turn(90);
    await tester.pumpAndSettle();
    // The slider of the azimuth comes back while nobody sees the card.
    await _tab(tester, 'Рация');
    expect(tester.takeException(), isNull);
    semantics.dispose();
  });

  testWidgets('a phone without a compass says so', (tester) async {
    tester.binding.defaultBinaryMessenger.setMockStreamHandler(
      const EventChannel('cyberlink/compass'),
      MockStreamHandler.inline(
        onListen: (_, events) =>
            events.error(code: 'compass', message: 'В телефоне нет компаса'),
      ),
    );
    await _open(tester);
    await _tab(tester, 'Местность');
    await tester.tap(find.text('Включить компас'));
    await tester.pumpAndSettle();
    expect(find.text('В телефоне нет компаса'), findsOneWidget);
    expect(find.text('Включить компас'), findsOneWidget);
  });

  testWidgets('advanced settings open the laboratory and the terrain', (
    tester,
  ) async {
    _phone(tester);
    final controller = await _open(tester);
    await _tab(tester, 'Рация');
    expect(find.text('Радиолаборатория'), findsNothing);
    await _tab(tester, 'Настройки');
    await tester.tap(find.text('Расширенные настройки'));
    await tester.pumpAndSettle();
    expect(controller.settings.advanced, isTrue);

    _radio.receive(encodeGeo(_polyana));
    await _poll(tester);
    await _tab(tester, 'Местность');
    await tester.runAsync(() => controller.findMe());
    await tester.pumpAndSettle();
    expect(find.text('Поиск рации по сигналу'), findsOneWidget);
    expect(find.text('Профиль рельефа и зона Френеля'), findsOneWidget);
    // The heights come from an asset, that is from outside of the test clock.
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 200)),
    );
    await tester.pumpAndSettle();
    expect(find.textContaining('Гора закрывает'), findsOneWidget);

    await _tab(tester, 'Рация');
    await tester.tap(find.text('Радиолаборатория'));
    await tester.pumpAndSettle();
    expect(find.text('433,175 МГц, полоса 125 кГц'), findsOneWidget);
    expect(find.text('SF7, обычный'), findsOneWidget);

    await tester.ensureVisible(find.text('Консоль'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Консоль'));
    await tester.pumpAndSettle();
    for (final (command, answer) in [
      ('/relay off', 'Рация приняла команду'),
      ('/hops 99', 'Не понимаю.'),
      ('/compress Привет', 'UTF-8 12 байт, рация передаст не больше 6'),
      ('/gps', '43.40450, 39.95600 ±5 м'),
    ]) {
      await tester.enterText(find.byType(TextField), command);
      await tester.testTextInput.receiveAction(TextInputAction.done);
      await tester.pumpAndSettle();
      expect(find.textContaining(answer), findsWidgets, reason: command);
    }
    expect(_radio.relay, isFalse);
    expect(_radio.hopLimit, 10);
  });

  testWidgets('a map goes to the chat in parts and opens on the other side', (
    tester,
  ) async {
    _phone(tester);
    final controller = await _open(tester);
    await _tab(tester, 'Местность');
    await tester.tap(find.text('Открыть карту'));
    await tester.pumpAndSettle();
    final map = tester.getCenter(find.byType(MapView).last);
    await tester.tapAt(map);
    await tester.tapAt(map + const Offset(60, -40));
    await tester.pumpAndSettle();
    expect(controller.route, hasLength(2));
    await tester.tap(find.text('Вода'));
    await tester.pumpAndSettle();
    await tester.tapAt(map + const Offset(-60, 40));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), 'Родник');
    await tester.tap(find.text('Поставить'));
    await tester.pumpAndSettle();
    expect(controller.marks.single.title, 'Родник');

    await tester.tap(find.byTooltip('Отправить карту'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Кому: Собеседник'));
    await tester.pump();
    await _poll(tester, 8);
    final sent = [
      for (final m in controller.radio.messages)
        if (!m.incoming) m,
    ];
    expect(sent.first.field, isA<RouteNote>());
    expect(sent.every((m) => m.status == MessageStatus.delivered), isTrue);

    // The same texts come from the second radio.
    controller.clearMap();
    final unread = controller.radio.unreadCount;
    for (final m in sent) {
      _radio.receive(m.wire);
    }
    await _poll(tester);
    expect(controller.radio.unreadCount, unread + 1);
    Navigator.of(tester.element(find.byType(MapView).last)).pop();
    await tester.pumpAndSettle();
    await _tab(tester, 'Чаты');
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    expect(find.textContaining('Часть маршрута'), findsNothing);
    await tester.tap(find.text('Открыть на карте'));
    await tester.pumpAndSettle();
    expect(controller.route, hasLength(2));
    expect(controller.marks.single.title, 'Родник');

    // Places are as private as the talk.
    controller.radio.logout();
    await tester.pumpAndSettle();
    expect(controller.route, isEmpty);
    expect(controller.marks, isEmpty);
    expect(controller.here, isNull);
  });

  testWidgets('held messages wait, SOS does not', (tester) async {
    final controller = await _open(tester);
    controller.radio.holding = true;
    controller.radio.send('Подождёт');
    await _poll(tester, 3);
    expect(controller.radio.queueCount, 1);
    await controller.startSos();
    await tester.pumpAndSettle();
    expect(controller.sosActive, isTrue);
    controller.radio.holding = false;
    await _poll(tester, 3);
    expect(controller.radio.queueCount, 0);
    controller.radio.holding = true;
    controller.radio.logout();
    expect(controller.radio.holding, isFalse);
    await _poll(tester);
  });

  testWidgets('tools of the phone and the pretend second radio', (
    tester,
  ) async {
    _phone(tester);
    final controller = await _open(tester);
    await _tab(tester, 'Рация');
    await tester.tap(find.text('QR-код'));
    await tester.pumpAndSettle();
    expect(find.bySemanticsLabel('Рисунок QR-кода'), findsNothing);
    await tester.enterText(find.byType(TextField), 'cyberlink1234');
    await tester.pumpAndSettle();
    expect(find.bySemanticsLabel('Рисунок QR-кода'), findsOneWidget);
    await tester.tap(find.byType(BackButton));
    await tester.pumpAndSettle();

    await tester.tap(find.text('Стенд двух раций'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Прислать точку в Красной Поляне'));
    await _poll(tester);
    expect(controller.places.single.point.lat, closeTo(43.6797, 1e-4));
    await tester.tap(find.text('Вторая рация на связи'));
    await _poll(tester);
    expect(_radio.peerReachable, isFalse);
  });

  testWidgets('incoming messages are read aloud until the app locks', (
    tester,
  ) async {
    final said = <String>[];
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      const MethodChannel('cyberlink/phone'),
      (call) async {
        if (call.method == 'speak') {
          said.add((call.arguments as Map)['text'] as String);
        }
        return null;
      },
    );
    final controller = await _open(tester);
    _radio.receive('Первое');
    await _poll(tester);
    expect(said, isEmpty);
    controller.autoSpeak = true;
    _radio.receive('Второе');
    await _poll(tester);
    expect(said.single.trim(), 'Второе');
    controller.radio.lock();
    await tester.pumpAndSettle();
    expect(controller.autoSpeak, isFalse);
    _radio.receive('Третье');
    await _poll(tester);
    expect(said, hasLength(1));
  });
}
