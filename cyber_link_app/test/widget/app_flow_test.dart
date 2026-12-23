import 'dart:convert';
import 'dart:math';
import 'dart:ui' show SemanticsAction;

import 'package:cyber_link_app/app/app.dart';
import 'package:cyber_link_app/app/state/app_controller.dart';
import 'package:cyber_link_app/core/backend/demo_node_transport.dart';
import 'package:cyber_link_app/core/backend/node_transport.dart';
import 'package:cyber_link_app/core/backend/radio_backend.dart';
import 'package:cyber_link_app/core/location.dart';
import 'package:cyber_link_app/core/storage/app_settings.dart';
import 'package:cyber_link_app/shared/models/message.dart';
import 'package:cyber_link_app/shared/models/trust.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

late DemoNodeTransport _transport;

AppController _controller({
  MethodChannel? background,
  String vault = 'Locked',
  bool paired = true,
  Future<GeoPoint> Function()? locate,
}) {
  _transport = DemoNodeTransport(
    vault: vault,
    now: () => TestWidgetsFlutterBinding.instance.clock.now(),
  )..e2ee = paired;
  final controller = AppController(
    background: background,
    radio: RadioBackend(_transport),
    locate: locate ?? () async => const GeoPoint(55.75222, 37.61556, 12),
  );
  addTearDown(controller.dispose);
  return controller;
}

Future<void> _openApp(WidgetTester tester, AppController controller) async {
  tester.view.physicalSize = const Size(400, 800);
  tester.view.devicePixelRatio = 1;
  addTearDown(tester.view.resetPhysicalSize);
  addTearDown(tester.view.resetDevicePixelRatio);
  await tester.pumpWidget(StealthMeshApp(controller: controller));
  await tester.pumpAndSettle();
}

Future<void> _unlock(WidgetTester tester) async {
  await tester.enterText(find.byType(TextField), '1234');
  await tester.tap(find.text('Войти'));
  await tester.pumpAndSettle();
}

Future<void> _polls(WidgetTester tester, int count) async {
  for (var i = 0; i < count; i++) {
    await tester.pump(const Duration(seconds: 1));
  }
  await tester.pump();
}

void main() {
  testWidgets('new radio: codes, pairing with digits, first message', (
    tester,
  ) async {
    final controller = _controller(vault: 'Uninitialized', paired: false);
    await _openApp(tester, controller);
    expect(find.textContaining('Демо-режим'), findsOneWidget);

    await tester.enterText(find.byType(TextField).first, '1234');
    await tester.enterText(find.byType(TextField).last, '1234');
    await tester.tap(find.text('Создать ключи'));
    await tester.pumpAndSettle();
    expect(find.textContaining('два разных PIN-кода'), findsOneWidget);

    await tester.enterText(find.byType(TextField).last, '9999');
    await tester.tap(find.text('Создать ключи'));
    await tester.pumpAndSettle();
    expect(find.byType(NavigationBar), findsOneWidget);

    await tester.tap(find.text('Сопряжение не выполнено'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Рации рядом: по Wi-Fi 2,4 ГГц'));
    await tester.pump();
    await _polls(tester, 2);
    expect(find.text('482-915'), findsOneWidget);
    await tester.tap(find.text('Коды совпадают'));
    await tester.pump();
    expect(find.textContaining('на второй рации'), findsOneWidget);
    await _polls(tester, 2);
    await tester.pumpAndSettle();
    expect(find.textContaining('собеседник проверен'), findsOneWidget);
    // The code was confirmed on this phone, so the peer is verified.
    expect(controller.peerTrust, PeerTrust.verified);

    await tester.tap(find.byType(BackButton));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), 'Привет');
    await tester.pump();
    await tester.tap(find.byTooltip('Отправить'));
    await tester.pump();
    expect(find.text('Доставлено'), findsNothing);
    await _polls(tester, 3);
    expect(find.text('Доставлено'), findsOneWidget);
    expect(find.text('Принято'), findsOneWidget);
    expect(controller.radio.unreadCount, 0);
  });

  testWidgets('four tabs show only what the firmware supports', (tester) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    expect(find.byType(NavigationDestination), findsNWidgets(4));

    await tester.tap(find.text('Рация').last);
    await tester.pumpAndSettle();
    expect(find.text('Батарея 82%'), findsOneWidget);
    expect(find.text('Демо-радио'), findsOneWidget);
    expect(find.textContaining('Нет данных'), findsNothing);
    expect(find.textContaining('Недоступно'), findsNothing);
  });

  testWidgets('a wrong code keeps the radio closed and counts attempts', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await tester.enterText(find.byType(TextField), '1');
    await tester.tap(find.text('Войти'));
    await tester.pumpAndSettle();
    expect(find.textContaining('состоит из 4 цифр'), findsOneWidget);

    await tester.enterText(find.byType(TextField), '0000');
    await tester.tap(find.text('Войти'));
    await tester.pumpAndSettle();
    expect(find.textContaining('Осталось попыток: 4'), findsOneWidget);
    expect(find.byType(NavigationBar), findsNothing);
  });

  testWidgets('locking hides an open chat', (tester) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    _transport.receive('личное');
    await _polls(tester, 1);
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    expect(find.text('личное'), findsOneWidget);

    controller.radio.lock();
    await tester.pumpAndSettle();
    expect(find.text('личное', skipOffstage: false), findsNothing);
    expect(find.text('Войти'), findsOneWidget);
  });

  testWidgets('SOS repeats with the position until stopped', (tester) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    Iterable<Object?> sent() =>
        _transport.messages.where((m) => m['st'] != 'rx').map((m) => m['text']);

    await tester.tap(find.byTooltip('Сигнал SOS'));
    await tester.pumpAndSettle();
    expect(find.textContaining('открытый сигнал'), findsOneWidget);
    expect(find.textContaining('Никто не подтверждает'), findsOneWidget);
    await tester.tap(find.text('Подать SOS'));
    await tester.pumpAndSettle();
    await _polls(tester, 5);
    expect(sent().last, 'SOS! Нужна помощь @GEOAFUSNgA5ZZQADA');
    expect(controller.radio.messages, isEmpty);
    expect(_transport.messages.single['st'], 'sos_tx');
    final first = sent().length;

    await _polls(tester, 32);
    expect(sent().length, greaterThan(first));
    await tester.tap(find.text('Остановить'));
    await _polls(tester, 5);
    final stopped = sent().length;
    await _polls(tester, 40);
    expect(sent().length, stopped);
  });

  testWidgets('SOS goes out even when the position is unknown', (tester) async {
    final controller = _controller(
      locate: () async => throw const LocationUnavailable('нет GPS'),
    );
    await _openApp(tester, controller);
    await _unlock(tester);
    controller.startSos();
    await _polls(tester, 3);
    expect(_transport.messages.first['text'], 'SOS! Нужна помощь');
    controller.stopSos();
    expect(await controller.sendLocation(), 'нет GPS');
  });

  testWidgets('SOS is accessible without pairing and separate from chat', (
    tester,
  ) async {
    final controller = _controller(paired: false);
    await _openApp(tester, controller);
    await _unlock(tester);
    _transport.receiveSos('Помощь @GEOAFUSNgA5ZZQADA');
    await _polls(tester, 1);
    expect(find.textContaining('отправитель не проверен'), findsOneWidget);
    await tester.tap(find.textContaining('отправитель не проверен'));
    await tester.pumpAndSettle();
    expect(find.textContaining('55.75222'), findsOneWidget);
    expect(controller.radio.messages, isEmpty);
    final button = find.byTooltip('Сигнал SOS');
    expect(
      tester
          .getSemantics(button)
          .getSemanticsData()
          .hasAction(SemanticsAction.tap),
      isTrue,
    );
    await tester.tap(button);
    await tester.pumpAndSettle();
    await tester.tap(find.text('Подать SOS'));
    await tester.pumpAndSettle();
    expect(controller.sosActive, isTrue);
    expect(controller.radio.node!.sosSent, 1);
  });

  testWidgets('radio range follows negotiation and shows rollback', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    _transport.peerReachable = false;
    await tester.tap(find.text('Рация').last);
    await tester.pumpAndSettle();
    await Scrollable.ensureVisible(
      tester.element(find.text('Дальняя')),
      alignment: 0.5,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Дальняя'));
    await tester.pump();
    await tester.pump();
    expect(find.textContaining('Ждём согласия'), findsOneWidget);
    await _polls(tester, 1);
    expect(find.textContaining('Проверяем связь'), findsOneWidget);
    await _polls(tester, 1);
    expect(find.textContaining('остались на прежней'), findsOneWidget);
    expect(controller.radio.node!.range, 'near');
  });

  testWidgets('quick phrases need confirmation, double tap queues once', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    expect(find.textContaining('до закрытия приложения'), findsOneWidget);
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    expect(find.text('Ещё не слышали'), findsOneWidget);
    for (final phrase in [
      'На связи',
      'Принял',
      'Жду на точке',
      'Выдвигаюсь',
      'Нужна помощь',
      'Проверка связи',
    ]) {
      expect(find.text(phrase), findsOneWidget);
    }
    await tester.tap(find.text('Принял'));
    await tester.pumpAndSettle();
    expect(controller.radio.messages, isEmpty);
    await tester.tap(find.text('Отмена'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Принял'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Отправить'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), 'один\nраз');
    await tester.pump();
    await tester.tap(find.byTooltip('Отправить'));
    await tester.tap(find.byTooltip('Отправить'));
    await tester.pump();
    expect(
      controller.radio.messages.where((m) => !m.incoming).map((m) => m.text),
      ['Принял', 'один раз'],
    );
  });

  testWidgets(
    'opt in, private incoming notifications only in background, app lock keeps them',
    (tester) async {
      const channel = MethodChannel('test/background');
      final calls = <MethodCall>[];
      final messenger = tester.binding.defaultBinaryMessenger;
      messenger.setMockMethodCallHandler(channel, (call) async {
        calls.add(call);
        return true;
      });
      addTearDown(() => messenger.setMockMethodCallHandler(channel, null));
      final controller = _controller(background: channel);
      await _openApp(tester, controller);
      await _unlock(tester);
      await tester.tap(find.text('Настройки').last);
      await tester.pumpAndSettle();
      await tester.tap(find.text('Уведомления в фоне'));
      await tester.pumpAndSettle();
      expect(find.textContaining('расходует заряд'), findsOneWidget);
      expect(calls, isEmpty);
      await tester.tap(find.text('Продолжить'));
      await tester.pumpAndSettle();
      expect(calls.map((c) => c.method), ['permission', 'start']);
      _transport.receive('видно');
      await _polls(tester, 1);
      controller.setPaused(true);
      _transport.receive('секрет');
      _transport.receiveSos('открытый');
      _transport.messages.add({'id': 0, 'st': 'sos_tx', 'text': 'свой'});
      for (var i = 0; i < 2; i++) {
        await messenger.handlePlatformMessage(
          channel.name,
          channel.codec.encodeMethodCall(const MethodCall('poll')),
          (_) {},
        );
        await tester.pump();
      }
      expect(calls.map((c) => c.method), [
        'permission',
        'start',
        'message',
        'message',
      ]);
      expect(calls.every((c) => c.arguments == null), isTrue);
      // The app locks itself after a minute in the pocket: that must not end them.
      controller.radio.lock();
      await tester.pumpAndSettle();
      _transport.receive('после блокировки');
      await messenger.handlePlatformMessage(
        channel.name,
        channel.codec.encodeMethodCall(const MethodCall('poll')),
        (_) {},
      );
      await tester.pump();
      expect(calls.map((c) => c.method).skip(4), ['message']);
      controller.radio.logout();
      await tester.pumpAndSettle();
      expect(calls.last.method, 'stop');
      expect(
        AppSettings.fromJson(controller.settings.toJson()).notifications,
        isTrue,
      );
      controller.setPaused(false);
      await _unlock(tester);
      await controller.setNotifications(false);
      expect(calls.last.method, 'stop');
      expect(controller.settings.notifications, isFalse);
    },
  );

  testWidgets('the send icon can be seen in every palette', (tester) async {
    final controller = _controller(vault: 'Locked');
    await _openApp(tester, controller);
    await _unlock(tester);
    await _polls(tester, 2);
    for (final palette in AppPalette.values) {
      for (final accent in AppBlackWhiteAccent.values) {
        for (final mode in [AppThemeMode.light, AppThemeMode.dark]) {
          controller.updateSettings(
            controller.settings.copyWith(
              palette: palette,
              blackWhiteAccent: accent,
              themeMode: mode,
            ),
          );
          await tester.pumpAndSettle();
          if (find.byTooltip('Отправить').evaluate().isEmpty) {
            Navigator.of(tester.element(find.byType(NavigationBar)))
                .pushNamed('/conversation');
            await tester.pumpAndSettle();
            await tester.enterText(find.byType(TextField).last, 'x');
            await tester.pumpAndSettle();
          }
          final icon = tester.element(find.byIcon(Icons.send_rounded));
          final colors = Theme.of(icon).colorScheme;
          expect(IconTheme.of(icon).color, colors.onPrimary);
          final a = colors.onPrimary.computeLuminance();
          final b = colors.primary.computeLuminance();
          final ratio = (max(a, b) + .05) / (min(a, b) + .05);
          expect(ratio, greaterThan(4.5), reason: '$palette $accent $mode');
        }
      }
    }
  });

  testWidgets('theme can be switched from system to dark', (tester) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);

    expect(controller.settings.themeMode, AppThemeMode.system);
    await tester.tap(find.text('Настройки').last);
    await tester.pumpAndSettle();
    await tester.tap(find.text('Оформление'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Тёмная'));
    await tester.pumpAndSettle();

    expect(controller.settings.themeMode, AppThemeMode.dark);
  });

  testWidgets(
    'icon size preference changes rendered action icons immediately',
    (tester) async {
      final controller = _controller();
      await _openApp(tester, controller);
      await _unlock(tester);

      final search = tester.widget<IconButton>(
        find
            .ancestor(
              of: find.byTooltip('Ещё не слышали'),
              matching: find.byType(IconButton),
            )
            .first,
      );
      expect(search.iconSize, 24);

      await controller.updateSettings(
        controller.settings.copyWith(largeTargets: true),
      );
      await tester.pumpAndSettle();
      final largeSearch = tester.widget<IconButton>(
        find
            .ancestor(
              of: find.byTooltip('Ещё не слышали'),
              matching: find.byType(IconButton),
            )
            .first,
      );
      expect(largeSearch.iconSize, 34);

      await controller.updateSettings(
        controller.settings.copyWith(largeTargets: false),
      );
      await tester.pumpAndSettle();
      expect(
        tester
            .widget<IconButton>(
              find
                  .ancestor(
                    of: find.byTooltip('Ещё не слышали'),
                    matching: find.byType(IconButton),
                  )
                  .first,
            )
            .iconSize,
        24,
      );
    },
  );

  testWidgets('emoji picker inserts at the caret and keeps send action', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    await tester.tap(find.text('Собеседник').first);
    await tester.pumpAndSettle();

    final composer = find.byType(TextField).first;
    await tester.enterText(composer, 'Привет');
    await tester.pump();
    await tester.tap(find.byTooltip('Вставить эмодзи'));
    await tester.pumpAndSettle();
    expect(find.text('Недавние и популярные'), findsOneWidget);
    await tester.tap(find.text('😂'));
    await tester.pumpAndSettle();

    final updatedComposer = tester.widget<TextField>(
      find.byType(TextField).first,
    );
    expect(updatedComposer.controller!.text, 'Привет😂');
    expect(find.byIcon(Icons.send_rounded), findsOneWidget);
    expect(controller.settings.recentEmojis.first, '😂');
  });

  testWidgets(
    'appearance provides expressive palettes and typography choices',
    (tester) async {
      final controller = _controller();
      await _openApp(tester, controller);
      await _unlock(tester);
      await tester.tap(find.text('Настройки').last);
      await tester.pumpAndSettle();
      await tester.tap(find.text('Оформление'));
      await tester.pumpAndSettle();

      expect(find.text('Океан'), findsOneWidget);
      expect(find.text('Чёрный и белый'), findsOneWidget);
      await tester.scrollUntilVisible(
        find.text('Крупные значки'),
        300,
        scrollable: find.byType(Scrollable).first,
      );
      expect(find.text('Крупные значки'), findsOneWidget);

      await tester.tap(find.text('Шрифт приложения'));
      await tester.pumpAndSettle();
      expect(
        find.text('Привет! Как проходит твой день? Ёжик уже дома.'),
        findsNWidgets(3),
      );
      await tester.tap(find.text('С засечками'));
      await tester.pumpAndSettle();
      expect(controller.settings.fontFamily, AppFontFamily.lora);
    },
  );

  testWidgets(
    'individual chat wallpaper changes do not replace global wallpaper',
    (tester) async {
      final controller = _controller();
      await _openApp(tester, controller);
      await _unlock(tester);
      await tester.tap(find.text('Собеседник').first);
      await tester.pumpAndSettle();
      await tester.tap(find.byTooltip('Меню беседы'));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Фон чата'));
      await tester.pumpAndSettle();

      expect(find.text('Предпросмотр'), findsOneWidget);
      expect(find.text('Без фона'), findsOneWidget);
      await tester.tap(find.text('Серо-голубой'));
      await tester.pumpAndSettle();
      await tester.scrollUntilVisible(
        find.text('Применить'),
        250,
        scrollable: find.byType(Scrollable).first,
      );
      await tester.tap(find.text('Применить'));
      await tester.pumpAndSettle();

      expect(controller.settings.wallpaperFor('peer').id, 'solid-blue');
      expect(
        controller.settings.wallpaperFor('other').id,
        controller.settings.defaultWallpaper.id,
      );
    },
  );

  testWidgets(
    'a radio paired elsewhere is not trusted until the code is checked',
    (tester) async {
      final controller = _controller();
      await _openApp(tester, controller);
      await _unlock(tester);
      expect(find.textContaining('не проверен'), findsOneWidget);

      await tester.tap(find.byTooltip('Собеседник и ключ'));
      await tester.pumpAndSettle();
      expect(find.text('Не проверен'), findsOneWidget);
      expect(find.textContaining('Групповые'), findsNothing);
    },
  );

  testWidgets('a poll vote counts only once the radio confirms it', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    _transport.receive('@POLLКуда идём?|Река;Хребет');
    await _polls(tester, 1);
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    expect(find.text('Куда идём?'), findsOneWidget);

    _transport.peerReachable = false;
    await tester.tap(find.text('Река'));
    await tester.pump();
    expect(find.textContaining('Ваш голос ещё не доставлен'), findsOneWidget);
    await _polls(tester, 4);
    expect(find.textContaining('не доставлено'), findsOneWidget);

    _transport.receive('@R1|Опрос: Куда идём?|Голос: Хребет');
    await _polls(tester, 1);
    expect(find.text('Хребет · собеседник'), findsOneWidget);
  });

  testWidgets('network tab: queue, link check and a log without texts', (
    tester,
  ) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    _transport.peerReachable = false;
    await tester.tap(find.text('Сеть').last);
    await tester.pumpAndSettle();
    controller.radio.send('Секретный текст');
    controller.radio.send('Второе');
    await tester.pump();
    expect(find.text('Очередь (2)'), findsOneWidget);
    await tester.tap(find.byTooltip('Убрать из очереди'));
    await tester.pump();
    expect(find.text('Очередь (1)'), findsOneWidget);

    // Past the button, so the navigation bar does not cover it.
    await tester.scrollUntilVisible(find.byType(SwitchListTile), 100);
    await tester.tap(find.text('Проверить: пять запросов к рации'));
    await tester.pump();
    await tester.pumpAndSettle();
    await tester.scrollUntilVisible(find.text('Ответов 5 из 5'), -200);
    expect(find.text('Ответов 5 из 5'), findsOneWidget);
    expect(
      controller.radio.events.any((e) => e.text.contains('Секретный')),
      isFalse,
    );

    await tester.scrollUntilVisible(find.byType(SwitchListTile), 100);
    expect(find.text('Рации слышат друг друга напрямую'), findsNothing);
    expect(find.text('Путь пока неизвестен'), findsOneWidget);
    await tester.tap(find.byType(SwitchListTile));
    await _polls(tester, 1);
    expect(_transport.relay, isFalse);
    expect(controller.radio.node!.relay, isFalse);

    await tester.scrollUntilVisible(find.byType(Slider), 100);
    expect(find.text('Раций по пути: до 10'), findsOneWidget);
    await tester.drag(find.byType(Slider), const Offset(600, 0));
    await _polls(tester, 3);
    expect(_transport.hopLimit, 15);
    // The queue above has become shorter meanwhile.
    await tester.scrollUntilVisible(find.text('Раций по пути: до 15'), -100);
    expect(find.text('Раций по пути: до 15'), findsOneWidget);
  });

  testWidgets('a refused location is asked for once, not every second', (
    tester,
  ) async {
    var asked = 0;
    final controller = _controller(
      locate: () async {
        asked++;
        throw const LocationUnavailable('Нет доступа к геолокации.');
      },
    );
    await _openApp(tester, controller);
    await _unlock(tester);
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    await tester.tap(find.byTooltip('Координаты и полевые инструменты'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Точки и маршрут'));
    await tester.pumpAndSettle();
    for (var i = 0; i < 3; i++) {
      _transport.receive('Сообщение $i');
      await _polls(tester, 1);
    }
    expect(find.text('Нет доступа к геолокации.'), findsOneWidget);
    expect(asked, 1);
  });

  testWidgets('the peer is renamed from the contacts screen', (tester) async {
    final controller = _controller();
    await _openApp(tester, controller);
    await _unlock(tester);
    await tester.tap(find.byTooltip('Собеседник и ключ'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Изменить имя'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byType(TextField), 'Аня');
    await tester.tap(find.text('Сохранить'));
    await tester.pumpAndSettle();
    expect(find.text('Аня'), findsOneWidget);
  });

  testWidgets('a list pulled past its end does not stretch the text', (
    tester,
  ) async {
    await _openApp(tester, _controller());
    await _unlock(tester);
    await tester.tap(find.text('Рация').last);
    await tester.pumpAndSettle();
    expect(find.byType(StretchingOverscrollIndicator), findsNothing);
  });

  testWidgets('a poll too long for one radio packet cannot be sent', (
    tester,
  ) async {
    await _openApp(tester, _controller());
    await _unlock(tester);
    await tester.tap(find.text('Собеседник'));
    await tester.pumpAndSettle();
    await tester.tap(find.byTooltip('Координаты и полевые инструменты'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Опрос'));
    await tester.pumpAndSettle();
    final fields = find.descendant(
      of: find.byType(AlertDialog),
      matching: find.byType(TextField),
    );
    await tester.enterText(fields.at(0), 'Щ' * 48);
    for (var i = 1; i <= 4; i++) {
      await tester.enterText(fields.at(i), 'Щ' * 22);
    }
    await tester.pumpAndSettle();
    expect(find.textContaining('Слишком длинно'), findsOneWidget);
    final send = find.widgetWithText(FilledButton, 'Отправить');
    expect(tester.widget<FilledButton>(send).onPressed, isNull);
  });

  testWidgets(
    'old firmware hides new sections; key days slider sends once and rolls back on refusal',
    (tester) async {
      final transport = _TestRadioTransport();
      final controller = AppController(radio: RadioBackend(transport));
      addTearDown(controller.dispose);
      await _openApp(tester, controller);
      await _unlock(tester);

      await tester.tap(find.text('Сеть').last);
      await tester.pumpAndSettle();
      await tester.scrollUntilVisible(
        find.textContaining('Журнал событий'),
        200,
      );
      expect(find.text('Ключи переписки'), findsNothing);
      expect(find.text('Режим позывного'), findsNothing);

      transport.state['key_days'] = 7;
      await _polls(tester, 1);
      await tester.pumpAndSettle();
      await tester.scrollUntilVisible(find.text('Ключи переписки'), 200);
      expect(find.text('Новые ключи каждые 7 дней'), findsOneWidget);
      expect(
        find.text(
          'Ключи хранятся на карте памяти рации в зашифрованном виде. '
          'Без карты рации берут новые ключи при каждом включении.',
        ),
        findsOneWidget,
      );
      expect(find.textContaining('Возраст ключей'), findsNothing);

      transport.state['key_age_h'] = 5;
      await _polls(tester, 1);
      await tester.pumpAndSettle();
      expect(find.text('Возраст ключей: 5 часов'), findsOneWidget);

      final keySlider = find.byWidgetPredicate(
        (w) => w is Slider && w.max == 30,
      );
      await tester.scrollUntilVisible(keySlider, 150);
      await tester.pumpAndSettle();
      final gesture = await tester.startGesture(tester.getCenter(keySlider));
      await gesture.moveBy(const Offset(40, 0));
      await tester.pump();
      await gesture.moveBy(const Offset(40, 0));
      await tester.pump();
      expect(transport.radioPosts, isEmpty);
      await gesture.up();
      await tester.pumpAndSettle();
      expect(transport.radioPosts, hasLength(1));
      expect(transport.radioPosts.single.keys, ['key_days']);
      expect(int.parse(transport.radioPosts.single['key_days']!), isNot(7));

      transport.state['key_days'] = 7;
      transport.radioPosts.clear();
      transport.radioCode = 409;
      transport.radioBody = 'Отказ карты памяти';
      await _polls(tester, 1);
      await tester.pumpAndSettle();
      final failGesture = await tester.startGesture(
        tester.getCenter(keySlider),
      );
      await failGesture.moveBy(const Offset(100, 0));
      await tester.pump();
      await failGesture.up();
      await tester.pumpAndSettle();
      expect(transport.radioPosts, hasLength(1));
      expect(find.text('Отказ карты памяти'), findsOneWidget);
      expect(find.text('Новые ключи каждые 7 дней'), findsOneWidget);
      expect(tester.widget<Slider>(keySlider).value, 7);
    },
  );

  testWidgets(
    'callsign mode validates input, shows both banners, marks open bubble, and turns off cleanly',
    (tester) async {
      final controller = _controller();
      await _openApp(tester, controller);
      await _unlock(tester);

      await tester.tap(find.text('Сеть').last);
      await tester.pumpAndSettle();
      await tester.scrollUntilVisible(find.text('Режим позывного'), 250);
      await tester.pumpAndSettle();
      final callsignSwitch = find.descendant(
        of: find.widgetWithText(SwitchListTile, 'Открытая передача 1 Вт'),
        matching: find.byType(Switch),
      );
      await tester.tap(callsignSwitch);
      await tester.pumpAndSettle();

      expect(
        find.text(
          'Мощность 1 Вт вместо 10 мВт. Для радиолюбителей с позывным. '
          'Шифровать в этом режиме нельзя: сообщения сможет прочитать любой, '
          'позывной уходит в эфир.',
        ),
        findsOneWidget,
      );
      final enableButton = find.widgetWithText(FilledButton, 'Включить');
      final field = find.descendant(
        of: find.byType(AlertDialog),
        matching: find.byType(TextField),
      );
      expect(tester.widget<FilledButton>(enableButton).onPressed, isNull);
      for (final invalid in [
        'r1',
        'r1234567890',
        'abcdef',
        '123456',
        'р1абв',
        'r1-abc',
      ]) {
        await tester.enterText(field, invalid);
        await tester.pump();
        expect(
          tester.widget<FilledButton>(enableButton).onPressed,
          isNull,
          reason: 'invalid callsign: $invalid',
        );
      }

      await tester.enterText(field, 'ra1/abc');
      await tester.pump();
      expect(tester.widget<FilledButton>(enableButton).onPressed, isNotNull);
      await tester.tap(enableButton);
      await tester.pumpAndSettle();
      expect(_transport.callsign, 'RA1/ABC');
      expect(_transport.powerMw, 1000);

      await tester.tap(find.text('Чаты').last);
      await tester.pumpAndSettle();
      await tester.tap(find.text('Собеседник'));
      await tester.pumpAndSettle();
      expect(
        find.text('Открытый текст: сообщения может прочитать любой'),
        findsOneWidget,
      );
      expect(
        find.text('Собеседник не проверен: код не сверялся здесь'),
        findsOneWidget,
      );

      await tester.enterText(find.byType(TextField), 'Привет в эфир');
      await tester.pump();
      await tester.tap(find.byTooltip('Отправить'));
      await tester.pump();
      await _polls(tester, 3);
      final openIcons = find.byIcon(Icons.lock_open);
      expect(openIcons, findsWidgets);
      final hasOpenLabel = openIcons.evaluate().any(
        (e) => (e.widget as Icon).semanticLabel == 'открытый текст',
      );
      expect(hasOpenLabel, isTrue);

      await tester.tap(find.byType(BackButton));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Сеть').last);
      await tester.pumpAndSettle();
      await tester.scrollUntilVisible(find.text('Позывной RA1/ABC'), 250);
      await tester.tap(
        find.descendant(
          of: find.widgetWithText(SwitchListTile, 'Позывной RA1/ABC'),
          matching: find.byType(Switch),
        ),
      );
      await tester.pumpAndSettle();
      expect(find.byType(AlertDialog), findsNothing);
      expect(_transport.callsign, '');

      await tester.tap(find.text('Чаты').last);
      await tester.pumpAndSettle();
      await tester.tap(find.text('Собеседник'));
      await tester.pumpAndSettle();
      expect(
        find.text('Открытый текст: сообщения может прочитать любой'),
        findsNothing,
      );
      expect(
        find.text('Собеседник не проверен: код не сверялся здесь'),
        findsOneWidget,
      );
    },
  );
}

class _TestRadioTransport implements NodeTransport {
  @override
  bool get isDemo => false;

  final Map<String, Object?> state = <String, Object?>{
    'node': 1,
    'peer': 2,
    'vault': 'Armed',
    'e2ee': true,
    'pair': 5,
    'session': 1,
    'peer_fp': 'A',
    'pod': 'Test',
    'mtu': 219,
    'tamper': 'OK',
    'msgs': <Object?>[],
  };
  final List<Map<String, String>> radioPosts = <Map<String, String>>[];
  int radioCode = 200;
  String radioBody = 'OK';

  @override
  Future<NodeReply> get(String path) async =>
      (code: 200, body: jsonEncode(state));

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    if (path == '/api/radio') {
      radioPosts.add(Map<String, String>.of(fields));
      if (radioCode == 200 && fields['key_days'] != null) {
        state['key_days'] = int.parse(fields['key_days']!);
      }
      return (code: radioCode, body: radioBody);
    }
    return (code: 200, body: 'OK');
  }
}
