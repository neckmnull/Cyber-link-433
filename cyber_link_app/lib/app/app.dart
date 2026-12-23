import 'package:flutter/material.dart';
import 'package:flutter_localizations/flutter_localizations.dart';

import '../app/state/app_gate.dart';
import '../app/theme/app_theme.dart';
import '../shared/widgets/ui_components.dart';
import 'router/app_router.dart';
import 'state/app_controller.dart';

class StealthMeshApp extends StatelessWidget {
  const StealthMeshApp({super.key, required this.controller});

  final AppController controller;

  @override
  Widget build(BuildContext context) {
    return AppControllerScope(
      controller: controller,
      child: AnimatedBuilder(
        animation: controller,
        builder: (context, _) {
          final settings = controller.settings;
          final platformBrightness =
              WidgetsBinding.instance.platformDispatcher.platformBrightness;
          return MaterialApp(
            title: 'Cyber-Link',
            debugShowCheckedModeBanner: false,
            theme: buildAppTheme(settings, Brightness.light),
            darkTheme: buildAppTheme(settings, Brightness.dark),
            themeMode: themeModeFor(settings.themeMode, platformBrightness),
            // Colour change is an effect: standard easing, short duration.
            themeAnimationStyle: AnimationStyle(
              duration: Durations.short4,
              curve: Easing.standard,
            ),
            locale: const Locale('ru'),
            supportedLocales: const <Locale>[Locale('ru'), Locale('en')],
            localizationsDelegates: const <LocalizationsDelegate<dynamic>>[
              GlobalMaterialLocalizations.delegate,
              GlobalWidgetsLocalizations.delegate,
              GlobalCupertinoLocalizations.delegate,
            ],
            scrollBehavior: const _NoStretch(),
            onGenerateRoute: AppRouter.onGenerateRoute,
            home: const AppGate(),
            builder: (context, child) {
              final media = MediaQuery.of(context);
              return MediaQuery(
                data: media.copyWith(
                  textScaler: TextScaler.linear(
                    media.textScaler.scale(1.0) * settings.textScale,
                  ),
                ),
                child: Listener(
                  onPointerDown: (_) => controller.noteInteraction(),
                  child: Focus(
                    onKeyEvent: (_, _) {
                      controller.noteInteraction();
                      return KeyEventResult.ignored;
                    },
                    child: IconTheme.merge(
                      data: IconThemeData(
                        size: settings.largeTargets ? 34 : 24,
                      ),
                      child: child ?? const SizedBox.shrink(),
                    ),
                  ),
                ),
              );
            },
          );
        },
      ),
    );
  }
}

/// Android 12+ stretches a list pulled past its end, which distorts the text
/// and looks like a rendering fault. Lists here simply stop.
class _NoStretch extends MaterialScrollBehavior {
  const _NoStretch();

  @override
  Widget buildOverscrollIndicator(
    BuildContext context,
    Widget child,
    ScrollableDetails details,
  ) => child;
}
