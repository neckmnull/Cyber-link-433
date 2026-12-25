import 'package:flutter/material.dart';
import 'package:flutter_localizations/flutter_localizations.dart';

import '../app/state/app_gate.dart';
import '../app/theme/app_theme.dart';
import '../core/storage/app_settings.dart';
import '../shared/widgets/ui_components.dart';
import 'router/app_router.dart';
import 'state/app_controller.dart';

class StealthMeshApp extends StatefulWidget {
  const StealthMeshApp({super.key, required this.controller});

  final AppController controller;

  @override
  State<StealthMeshApp> createState() => _StealthMeshAppState();
}

class _StealthMeshAppState extends State<StealthMeshApp> {
  AppSettings? _themedSettings;
  late ThemeData _lightTheme;
  late ThemeData _darkTheme;

  @override
  Widget build(BuildContext context) {
    final controller = widget.controller;
    return AppControllerScope(
      controller: controller,
      child: AnimatedBuilder(
        animation: controller,
        builder: (context, _) {
          final settings = controller.settings;
          if (!identical(_themedSettings, settings)) {
            _themedSettings = settings;
            _lightTheme = buildAppTheme(settings, Brightness.light);
            _darkTheme = buildAppTheme(settings, Brightness.dark);
          }
          final platformBrightness =
              WidgetsBinding.instance.platformDispatcher.platformBrightness;
          return MaterialApp(
            title: 'Cyber-Link',
            debugShowCheckedModeBanner: false,
            theme: _lightTheme,
            themeAnimationDuration: Duration.zero,
            darkTheme: _darkTheme,
            themeMode: settings.palette == AppPalette.nightVision
                ? ThemeMode.dark
                : themeModeFor(settings.themeMode, platformBrightness),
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
                  disableAnimations:
                      media.disableAnimations || settings.reducedMotion,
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
