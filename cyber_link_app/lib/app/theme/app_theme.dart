import 'package:flutter/material.dart';

import '../../core/storage/app_settings.dart';

/// Exact reference colors for each palette. These values are the single
/// source of truth for theme roles; they are never regenerated.
const Map<AppPalette, List<int>> kPaletteHexColors = <AppPalette, List<int>>{
  AppPalette.ocean: <int>[
    0xFF122C4F, // Midnight Navy
    0xFFFBF9E4, // Pearl
    0xFF000000, // Noir
    0xFF5B88B2, // Ocean Blue
  ],
  AppPalette.blackWhite: <int>[0xFF000000, 0xFFFFFFFF],
};

/// Material 3 shape scale, dp (m3.material.io, Compose ShapeTokens).
abstract final class M3Shape {
  static const double extraSmall = 4; // menus, snackbar, text field top
  static const double small = 8; // chips
  static const double medium = 12; // cards
  static const double large = 16; // FAB
  static const double extraLarge = 28; // dialogs, bottom sheets
}

/// Containers drawn by the app itself (cards, previews, tiles).
const double kCornerRadius = M3Shape.medium;

/// SOS only. Not a theme role: the alarm must look the same in every palette.
const Color kAlarmColor = Color(0xFFC62828);

const List<AppPalette> kAppPalettes = AppPalette.values;

Color _colorFromHex(int hex) => Color(hex);

/// Returns the exact palette colors, used for selection previews.
List<Color> palettePreviewColors(AppPalette palette) =>
    kPaletteHexColors[palette]!.map(_colorFromHex).toList();

TextTheme _fontTheme(
  TextTheme source,
  AppSettings settings,
  ColorScheme scheme,
) {
  TextStyle? style(TextStyle? original) {
    if (original == null) return null;
    return original.copyWith(
      fontFamily: settings.fontFamily.familyName,
      // Only the weight axis: Flutter does not map fontWeight onto a variable
      // font by itself. Width and optical size stay at the font's defaults.
      fontVariations: settings.fontFamily == AppFontFamily.robotoFlex
          ? <FontVariation>[
              FontVariation.weight(
                (original.fontWeight ?? FontWeight.w400).value.toDouble(),
              ),
            ]
          : null,
      color: original.color,
    );
  }

  return source
      .copyWith(
        displayLarge: style(source.displayLarge),
        displayMedium: style(source.displayMedium),
        displaySmall: style(source.displaySmall),
        headlineLarge: style(source.headlineLarge),
        headlineMedium: style(source.headlineMedium),
        headlineSmall: style(source.headlineSmall),
        titleLarge: style(source.titleLarge),
        titleMedium: style(source.titleMedium),
        titleSmall: style(source.titleSmall),
        bodyLarge: style(source.bodyLarge),
        bodyMedium: style(source.bodyMedium),
        bodySmall: style(source.bodySmall),
        labelLarge: style(source.labelLarge),
        labelMedium: style(source.labelMedium),
        labelSmall: style(source.labelSmall),
      )
      .apply(
        bodyColor: scheme.onSurface,
        displayColor: scheme.onSurface,
        fontFamily: settings.fontFamily.familyName,
      );
}

/// Exact role colors for a palette and brightness mode.
class _PaletteRoles {
  const _PaletteRoles({
    required this.primary,
    required this.onPrimary,
    required this.secondary,
    required this.onSecondary,
    required this.tertiary,
    required this.onTertiary,
    required this.surface,
    required this.onSurface,
  });

  final Color primary;
  final Color onPrimary;
  final Color secondary;
  final Color onSecondary;
  final Color tertiary;
  final Color onTertiary;
  final Color surface;
  final Color onSurface;
}

_PaletteRoles _rolesFor(AppPalette palette, Brightness brightness) {
  switch (palette) {
    case AppPalette.ocean:
      if (brightness == Brightness.dark) {
        return const _PaletteRoles(
          primary: Color(0xFF5B88B2), // Ocean Blue
          onPrimary: Color(0xFF000000), // Noir: Pearl on it is only 3.5:1
          secondary: Color(0xFFFBF9E4),
          onSecondary: Color(0xFF122C4F),
          tertiary: Color(0xFFE0B252), // Warnings: navy on navy is invisible
          onTertiary: Color(0xFF122C4F),
          surface: Color(0xFF122C4F), // Midnight Navy
          onSurface: Color(0xFFFBF9E4),
        );
      }
      return const _PaletteRoles(
        primary: Color(0xFF5B88B2), // Ocean Blue
        onPrimary: Color(0xFF000000), // Noir: Midnight Navy on it is 3.7:1
        secondary: Color(0xFF122C4F),
        onSecondary: Color(0xFFFBF9E4), // Pearl
        tertiary: Color(0xFF000000), // Noir
        onTertiary: Color(0xFFFBF9E4),
        surface: Color(0xFFFBF9E4), // Pearl
        onSurface: Color(0xFF122C4F),
      );
    case AppPalette.blackWhite:
      if (brightness == Brightness.dark) {
        return const _PaletteRoles(
          primary: Color(0xFFFFFFFF),
          onPrimary: Color(0xFF000000),
          secondary: Color(0xFF000000),
          onSecondary: Color(0xFFFFFFFF),
          tertiary: Color(0xFFFFFFFF),
          onTertiary: Color(0xFF000000),
          surface: Color(0xFF000000),
          onSurface: Color(0xFFFFFFFF),
        );
      }
      return const _PaletteRoles(
        primary: Color(0xFF000000),
        onPrimary: Color(0xFFFFFFFF),
        secondary: Color(0xFFFFFFFF),
        onSecondary: Color(0xFF000000),
        tertiary: Color(0xFF000000),
        onTertiary: Color(0xFFFFFFFF),
        surface: Color(0xFFFFFFFF),
        onSurface: Color(0xFF000000),
      );
  }
}

/// Applies the optional orange accent to the Black & White palette by
/// replacing the interactive/accent roles while keeping the black and
/// white surface, text and background colors unchanged.
_PaletteRoles _withBlackWhiteAccent(_PaletteRoles roles) {
  return _PaletteRoles(
    primary: const Color(kBlackWhiteAccentOrange),
    onPrimary: const Color(0xFF000000),
    secondary: const Color(kBlackWhiteAccentOrange),
    onSecondary: const Color(0xFF000000),
    // Warning text: the accent itself is only 2.9:1 on white.
    tertiary: roles.surface.computeLuminance() > 0.5
        ? const Color(0xFFA34000)
        : const Color(kBlackWhiteAccentOrange),
    onTertiary: roles.surface,
    surface: roles.surface,
    onSurface: roles.onSurface,
  );
}

ThemeData buildAppTheme(AppSettings settings, Brightness brightness) {
  var roles = _rolesFor(settings.palette, brightness);
  if (settings.palette == AppPalette.blackWhite &&
      settings.blackWhiteAccent == AppBlackWhiteAccent.orange) {
    roles = _withBlackWhiteAccent(roles);
  }
  // Raised surfaces are the background with a little text colour mixed in, so
  // they stay in the palette instead of the greys generated from the seed.
  Color raised(double amount) =>
      Color.lerp(roles.surface, roles.onSurface, amount)!;
  var scheme =
      ColorScheme.fromSeed(
        seedColor: roles.primary,
        brightness: brightness,
      ).copyWith(
        primary: roles.primary,
        onPrimary: roles.onPrimary,
        secondary: roles.secondary,
        onSecondary: roles.onSecondary,
        tertiary: roles.tertiary,
        onTertiary: roles.onTertiary,
        surface: roles.surface,
        onSurface: roles.onSurface,
        surfaceContainerLowest: roles.surface,
        surfaceContainerLow: raised(0.04),
        surfaceContainer: raised(0.06),
        surfaceContainerHigh: raised(0.09),
        surfaceContainerHighest: raised(0.12),
        primaryContainer: Color.lerp(roles.surface, roles.primary, 0.45),
        onPrimaryContainer: roles.onSurface,
        secondaryContainer: raised(0.14),
        onSecondaryContainer: roles.onSurface,
        tertiaryContainer: raised(0.12),
        onTertiaryContainer: roles.onSurface,
        onSurfaceVariant: raised(0.76),
        outline: raised(
          0.56,
        ), // 3:1 on the surface: borders of buttons and fields
        outlineVariant: raised(0.2),
        inverseSurface: roles.onSurface,
        onInverseSurface: roles.surface,
        inversePrimary: roles.surface,
      );
  if (settings.highContrast) {
    scheme = scheme.copyWith(
      outline: brightness == Brightness.dark ? Colors.white70 : Colors.black87,
      onSurfaceVariant: brightness == Brightness.dark
          ? Colors.white
          : Colors.black87,
    );
  }

  // englishLike carries the M3 type scale (size, weight, tracking, height);
  // white/black carry only colours, which _fontTheme sets from the scheme.
  final typography = _fontTheme(
    Typography.material2021().englishLike,
    settings,
    scheme,
  );
  // Ocean Blue is too light for button text, so its buttons use the text colour.
  final action = settings.palette == AppPalette.ocean
      ? scheme.onSurface
      : scheme.primary;
  final onAction = settings.palette == AppPalette.ocean
      ? scheme.surface
      : scheme.onPrimary;
  RoundedRectangleBorder rounded(double radius) =>
      RoundedRectangleBorder(borderRadius: BorderRadius.circular(radius));
  // M3 buttons: 40 dp tall, full corner, labelLarge; the tap target stays 48.
  const buttonSize = Size(64, 40);
  const pill = StadiumBorder();
  return ThemeData(
    useMaterial3: true,
    colorScheme: scheme,
    textTheme: typography,
    visualDensity: settings.density == ListDensity.compact
        ? VisualDensity.compact
        : VisualDensity.standard,
    scaffoldBackgroundColor: scheme.surface,
    iconTheme: IconThemeData(
      color: scheme.onSurface,
      size: settings.largeTargets ? 34 : 24,
    ),
    // M3 motion: Android gets predictive back (Android 14+), which falls back
    // to the fade-forwards transition elsewhere.
    pageTransitionsTheme: const PageTransitionsTheme(
      builders: <TargetPlatform, PageTransitionsBuilder>{
        TargetPlatform.android: PredictiveBackPageTransitionsBuilder(),
      },
    ),
    // App bar sits at level 0 and only changes colour when content scrolls under.
    appBarTheme: AppBarTheme(
      backgroundColor: WidgetStateColor.resolveWith(
        (states) => states.contains(WidgetState.scrolledUnder)
            ? scheme.surfaceContainer
            : scheme.surface,
      ),
      foregroundColor: scheme.onSurface,
      surfaceTintColor: Colors.transparent,
      centerTitle: false,
      elevation: 0,
      scrolledUnderElevation: 0,
      titleTextStyle: typography.titleLarge,
    ),
    navigationBarTheme: NavigationBarThemeData(
      backgroundColor: scheme.surfaceContainer,
      surfaceTintColor: Colors.transparent,
      indicatorColor: scheme.secondaryContainer,
      labelTextStyle: WidgetStateProperty.resolveWith(
        (states) => typography.labelMedium?.copyWith(
          color: states.contains(WidgetState.selected)
              ? scheme.onSurface
              : scheme.onSurfaceVariant,
        ),
      ),
    ),
    // The current M3 slider and progress bars; Flutter still draws the ones of
    // 2023 unless told otherwise.
    // ignore: deprecated_member_use
    sliderTheme: const SliderThemeData(year2023: false),
    progressIndicatorTheme: const ProgressIndicatorThemeData(
      // ignore: deprecated_member_use
      year2023: false,
    ),
    navigationRailTheme: NavigationRailThemeData(
      backgroundColor: scheme.surface,
      indicatorColor: scheme.secondaryContainer,
    ),
    // Filled card: surfaceContainerHighest at level 0.
    cardTheme: CardThemeData(
      elevation: 0,
      color: scheme.surfaceContainerHighest,
      surfaceTintColor: Colors.transparent,
      margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
      shape: rounded(M3Shape.medium),
    ),
    filledButtonTheme: FilledButtonThemeData(
      style: FilledButton.styleFrom(
        backgroundColor: action,
        foregroundColor: onAction,
        minimumSize: buttonSize,
        shape: pill,
        textStyle: typography.labelLarge,
      ),
    ),
    // Label in onSurface instead of primary: Ocean Blue on navy is below 4.5:1.
    outlinedButtonTheme: OutlinedButtonThemeData(
      style: OutlinedButton.styleFrom(
        foregroundColor: scheme.onSurface,
        side: BorderSide(color: scheme.outline),
        minimumSize: buttonSize,
        shape: pill,
        textStyle: typography.labelLarge,
      ),
    ),
    textButtonTheme: TextButtonThemeData(
      style: TextButton.styleFrom(
        foregroundColor: scheme.onSurface,
        minimumSize: buttonSize,
        shape: pill,
        textStyle: typography.labelLarge,
      ),
    ),
    floatingActionButtonTheme: FloatingActionButtonThemeData(
      shape: rounded(M3Shape.large),
    ),
    // Filled text field: surfaceContainerHighest, 4 dp top corners, indicator
    // line that thickens to 2 dp in the focus colour.
    inputDecorationTheme: InputDecorationTheme(
      filled: true,
      fillColor: scheme.surfaceContainerHighest,
      border: const UnderlineInputBorder(
        borderRadius: BorderRadius.vertical(
          top: Radius.circular(M3Shape.extraSmall),
        ),
      ),
      enabledBorder: UnderlineInputBorder(
        borderRadius: const BorderRadius.vertical(
          top: Radius.circular(M3Shape.extraSmall),
        ),
        borderSide: BorderSide(color: scheme.onSurfaceVariant),
      ),
      focusedBorder: UnderlineInputBorder(
        borderRadius: const BorderRadius.vertical(
          top: Radius.circular(M3Shape.extraSmall),
        ),
        borderSide: BorderSide(color: action, width: 2),
      ),
    ),
    chipTheme: ChipThemeData(
      shape: rounded(M3Shape.small),
      side: BorderSide(color: scheme.outlineVariant),
      selectedColor: scheme.secondaryContainer,
      labelStyle: typography.labelLarge,
    ),
    listTileTheme: ListTileThemeData(
      selectedTileColor: scheme.secondaryContainer,
      selectedColor: scheme.onSecondaryContainer,
      iconColor: scheme.onSurfaceVariant,
    ),
    dialogTheme: DialogThemeData(
      backgroundColor: scheme.surfaceContainerHigh,
      surfaceTintColor: Colors.transparent,
      shape: rounded(M3Shape.extraLarge),
      titleTextStyle: typography.headlineSmall,
      contentTextStyle: typography.bodyMedium?.copyWith(
        color: scheme.onSurfaceVariant,
      ),
    ),
    bottomSheetTheme: BottomSheetThemeData(
      showDragHandle: true,
      dragHandleColor: scheme.onSurfaceVariant,
      dragHandleSize: const Size(32, 4),
      shape: const RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(
          top: Radius.circular(M3Shape.extraLarge),
        ),
      ),
      backgroundColor: scheme.surfaceContainerLow,
      surfaceTintColor: Colors.transparent,
    ),
    snackBarTheme: SnackBarThemeData(
      backgroundColor: scheme.inverseSurface,
      contentTextStyle: typography.bodyMedium?.copyWith(
        color: scheme.onInverseSurface,
      ),
      actionTextColor: scheme.inversePrimary,
      behavior: SnackBarBehavior.floating,
      shape: rounded(M3Shape.extraSmall),
    ),
    popupMenuTheme: PopupMenuThemeData(
      color: scheme.surfaceContainer,
      surfaceTintColor: Colors.transparent,
      shape: rounded(M3Shape.extraSmall),
    ),
    dividerTheme: DividerThemeData(color: scheme.outlineVariant, space: 1),
  );
}
