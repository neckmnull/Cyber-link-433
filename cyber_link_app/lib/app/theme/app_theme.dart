import 'package:flutter/material.dart';

import '../../core/storage/app_settings.dart';
import 'radio_palette.dart';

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
  AppPalette.sirius: <int>[0xFF006480, 0xFF4C616B, 0xFFF6FAFD],
  AppPalette.violet: <int>[0xFF6750A4, 0xFF625B71, 0xFFFEF7FF],
  AppPalette.forest: <int>[0xFF2B6A45, 0xFF4F6354, 0xFFF6FBF4],
  AppPalette.nightVision: <int>[0xFFFF5A4F, 0xFFE8665D, 0xFF050000],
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

ColorScheme _oceanPalette(Brightness brightness) {
  final dark = brightness == Brightness.dark;
  final surface = dark ? const Color(0xFF122C4F) : const Color(0xFFFBF9E4);
  final onSurface = dark ? const Color(0xFFFBF9E4) : const Color(0xFF122C4F);
  const primary = Color(0xFF5B88B2);
  // Mix background and ink so raised surfaces stay within Midnight Navy/Pearl.
  Color raised(double amount) => Color.lerp(surface, onSurface, amount)!;
  return ColorScheme.fromSeed(
    seedColor: primary,
    brightness: brightness,
  ).copyWith(
    primary: primary,
    onPrimary: const Color(0xFF000000),
    secondary: onSurface,
    onSecondary: surface,
    tertiary: dark ? const Color(0xFFE0B252) : const Color(0xFF000000),
    onTertiary: dark ? const Color(0xFF122C4F) : const Color(0xFFFBF9E4),
    surface: surface,
    onSurface: onSurface,
    surfaceContainerLowest: surface,
    surfaceContainerLow: raised(0.04),
    surfaceContainer: raised(0.06),
    surfaceContainerHigh: raised(0.09),
    surfaceContainerHighest: raised(0.12),
    primaryContainer: Color.lerp(surface, primary, 0.42),
    onPrimaryContainer: onSurface,
    secondaryContainer: raised(0.14),
    onSecondaryContainer: onSurface,
    tertiaryContainer: raised(0.12),
    onTertiaryContainer: onSurface,
    onSurfaceVariant: raised(0.76),
    outline: raised(0.56),
    outlineVariant: raised(0.24),
    inverseSurface: onSurface,
    onInverseSurface: surface,
    inversePrimary: surface,
    surfaceTint: Colors.transparent,
  );
}

ColorScheme _blackWhitePalette(
  AppBlackWhiteAccent option,
  Brightness brightness,
) {
  final dark = brightness == Brightness.dark;
  final background = dark ? Colors.black : Colors.white;
  final foreground = dark ? Colors.white : Colors.black;
  final accent = option.hex;
  final base = ColorScheme.fromSeed(
    seedColor: Colors.black,
    brightness: brightness,
    dynamicSchemeVariant: DynamicSchemeVariant.monochrome,
  );
  return base.copyWith(
    primary: foreground,
    onPrimary: background,
    secondary: foreground,
    onSecondary: background,
    tertiary: foreground,
    onTertiary: background,
    primaryContainer: accent == null
        ? base.primaryContainer
        : Color.alphaBlend(
            Color(accent).withValues(alpha: dark ? 0.36 : 0.26),
            background,
          ),
    onPrimaryContainer: accent == null ? base.onPrimaryContainer : foreground,
    surface: background,
    onSurface: foreground,
    error: foreground,
    onError: background,
    errorContainer: base.surfaceContainerHighest,
    onErrorContainer: foreground,
    surfaceTint: Colors.transparent,
  );
}

double _contrastRatio(Color first, Color second) {
  final a = first.computeLuminance();
  final b = second.computeLuminance();
  return a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05);
}

Color _contrastingColor(
  Color color,
  Color background,
  double ratio, {
  double tint = 0,
}) {
  double contrast(Color ink) => _contrastRatio(
    ink,
    tint == 0
        ? background
        : Color.alphaBlend(ink.withValues(alpha: tint), background),
  );
  if (contrast(color) >= ratio) return color;
  final target = contrast(Colors.white) > contrast(Colors.black)
      ? Colors.white
      : Colors.black;
  var low = 0.0;
  var high = 1.0;
  for (var step = 0; step < 12; step++) {
    final middle = (low + high) / 2;
    if (contrast(Color.lerp(color, target, middle)!) >= ratio) {
      high = middle;
    } else {
      low = middle;
    }
  }
  return Color.lerp(color, target, high)!;
}

Color _contrastingAcross(Color color, List<Color> backgrounds, double ratio) {
  var result = color;
  for (final bg in backgrounds) {
    result = _contrastingColor(result, bg, ratio);
  }
  return result;
}

ColorScheme _amoledPalette(ColorScheme scheme) {
  const raisedSurface = Color(0xff202020);
  // Allow for the translucent background used by status chips.
  Color ink(Color color) =>
      _contrastingColor(color, raisedSurface, 4.55, tint: 0.12);
  Color paired(Color foreground, Color background) =>
      _contrastingColor(foreground, background, 4.55);

  final primary = ink(scheme.primary);
  final secondary = ink(scheme.secondary);
  final tertiary = ink(scheme.tertiary);
  final error = ink(scheme.error);
  return scheme.copyWith(
    surface: Colors.black,
    surfaceDim: Colors.black,
    surfaceBright: raisedSurface,
    surfaceContainerLowest: Colors.black,
    surfaceContainerLow: const Color(0xff080808),
    surfaceContainer: const Color(0xff101010),
    surfaceContainerHigh: const Color(0xff181818),
    surfaceContainerHighest: raisedSurface,
    surfaceTint: Colors.transparent,
    primary: primary,
    onPrimary: paired(scheme.onPrimary, primary),
    secondary: secondary,
    onSecondary: paired(scheme.onSecondary, secondary),
    tertiary: tertiary,
    onTertiary: paired(scheme.onTertiary, tertiary),
    error: error,
    onError: paired(scheme.onError, error),
    onPrimaryContainer: paired(
      scheme.onPrimaryContainer,
      scheme.primaryContainer,
    ),
    onSecondaryContainer: paired(
      scheme.onSecondaryContainer,
      scheme.secondaryContainer,
    ),
    onTertiaryContainer: paired(
      scheme.onTertiaryContainer,
      scheme.tertiaryContainer,
    ),
    onErrorContainer: paired(scheme.onErrorContainer, scheme.errorContainer),
    onSurface: ink(scheme.onSurface),
    onSurfaceVariant: ink(scheme.onSurfaceVariant),
    outline: _contrastingAcross(scheme.outline, const [
      Colors.black,
      raisedSurface,
    ], 3.05),
    outlineVariant: _contrastingColor(
      Color.alphaBlend(scheme.outlineVariant, raisedSurface),
      raisedSurface,
      3.05,
    ),
  );
}

ThemeData buildAppTheme(AppSettings settings, Brightness brightness) {
  final effectiveBrightness = settings.palette == AppPalette.nightVision
      ? Brightness.dark
      : brightness;
  final blackWhite = settings.palette == AppPalette.blackWhite;
  final accentHex = blackWhite ? settings.blackWhiteAccent.hex : null;
  final accentFill = accentHex == null ? null : Color(accentHex);
  final accentInk = accentFill == null
      ? null
      : accentFill.computeLuminance() > 0.179
      ? Colors.black
      : Colors.white;
  var scheme = blackWhite
      ? _blackWhitePalette(settings.blackWhiteAccent, effectiveBrightness)
      : kotlinRadioPalette(settings.palette, effectiveBrightness) ??
            _oceanPalette(effectiveBrightness);
  if (settings.pureBlackDark && effectiveBrightness == Brightness.dark) {
    scheme = _amoledPalette(scheme);
  }
  if (settings.highContrast) {
    scheme = scheme.copyWith(
      outline: effectiveBrightness == Brightness.dark
          ? Colors.white70
          : Colors.black87,
      onSurfaceVariant: effectiveBrightness == Brightness.dark
          ? Colors.white
          : Colors.black87,
    );
  }

  // Enforce >= 4.5:1 text contrast and >= 3.0:1 icon/outline contrast across
  // all surface containers in every palette and mode.
  final surfaces = <Color>[
    scheme.surface,
    scheme.surfaceContainerLow,
    scheme.surfaceContainer,
    scheme.surfaceContainerHigh,
    scheme.surfaceContainerHighest,
  ];
  final primary = _contrastingAcross(scheme.primary, surfaces, 4.55);
  final secondary = _contrastingAcross(scheme.secondary, surfaces, 4.55);
  final tertiary = _contrastingAcross(scheme.tertiary, surfaces, 4.55);
  final error = _contrastingAcross(scheme.error, surfaces, 4.55);
  scheme = scheme.copyWith(
    primary: primary,
    secondary: secondary,
    tertiary: tertiary,
    error: error,
    onSurface: _contrastingAcross(scheme.onSurface, surfaces, 4.55),
    onSurfaceVariant: _contrastingAcross(
      scheme.onSurfaceVariant,
      surfaces,
      4.55,
    ),
    onPrimary: _contrastingColor(scheme.onPrimary, primary, 4.55),
    onSecondary: _contrastingColor(scheme.onSecondary, secondary, 4.55),
    onTertiary: _contrastingColor(scheme.onTertiary, tertiary, 4.55),
    onError: _contrastingColor(scheme.onError, error, 4.55),
    onPrimaryContainer: _contrastingColor(
      scheme.onPrimaryContainer,
      scheme.primaryContainer,
      4.55,
    ),
    onSecondaryContainer: _contrastingColor(
      scheme.onSecondaryContainer,
      scheme.secondaryContainer,
      4.55,
    ),
    onTertiaryContainer: _contrastingColor(
      scheme.onTertiaryContainer,
      scheme.tertiaryContainer,
      4.55,
    ),
    onErrorContainer: _contrastingColor(
      scheme.onErrorContainer,
      scheme.errorContainer,
      4.55,
    ),
    onInverseSurface: _contrastingColor(
      scheme.onInverseSurface,
      scheme.inverseSurface,
      4.55,
    ),
    inversePrimary: _contrastingColor(
      scheme.inversePrimary,
      scheme.inverseSurface,
      4.55,
    ),
    outline: _contrastingAcross(scheme.outline, surfaces, 3.05),
  );

  final typography = _fontTheme(
    Typography.material2021().englishLike,
    settings,
    scheme,
  );
  final actionInk = blackWhite ? scheme.onSurface : scheme.primary;
  RoundedRectangleBorder rounded(double radius) =>
      RoundedRectangleBorder(borderRadius: BorderRadius.circular(radius));
  const buttonSize = Size(64, 40);
  // A pressed button gets sharper corners.
  final buttonShape = WidgetStateProperty.resolveWith<OutlinedBorder?>(
    (states) => RoundedRectangleBorder(
      borderRadius: BorderRadius.circular(
        states.contains(WidgetState.pressed) ? 8 : 20,
      ),
    ),
  );
  final buttonMotion = settings.reducedMotion
      ? Duration.zero
      : Durations.short3;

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
    pageTransitionsTheme: const PageTransitionsTheme(
      builders: <TargetPlatform, PageTransitionsBuilder>{
        TargetPlatform.android: PredictiveBackPageTransitionsBuilder(),
      },
    ),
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
      indicatorColor: accentFill ?? scheme.secondaryContainer,
      iconTheme: WidgetStateProperty.resolveWith(
        (states) => states.contains(WidgetState.selected)
            ? IconThemeData(color: accentInk ?? scheme.onSecondaryContainer)
            : IconThemeData(color: scheme.onSurfaceVariant),
      ),
      labelTextStyle: WidgetStateProperty.resolveWith(
        (states) => typography.labelMedium?.copyWith(
          fontWeight: FontWeight.w600,
          color: states.contains(WidgetState.selected)
              ? scheme.onSurface
              : scheme.onSurfaceVariant,
        ),
      ),
    ),
    // ignore: deprecated_member_use
    sliderTheme: const SliderThemeData(year2023: false),
    progressIndicatorTheme: const ProgressIndicatorThemeData(
      // ignore: deprecated_member_use
      year2023: false,
    ),
    navigationRailTheme: NavigationRailThemeData(
      backgroundColor: scheme.surface,
      indicatorColor: accentFill ?? scheme.secondaryContainer,
      selectedIconTheme: IconThemeData(
        color: accentInk ?? scheme.onSecondaryContainer,
      ),
      unselectedIconTheme: IconThemeData(color: scheme.onSurfaceVariant),
    ),
    floatingActionButtonTheme: FloatingActionButtonThemeData(
      backgroundColor: accentFill,
      foregroundColor: accentInk,
      shape: rounded(M3Shape.large),
    ),
    cardTheme: CardThemeData(
      elevation: 0,
      color: scheme.surfaceContainer,
      surfaceTintColor: Colors.transparent,
      margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(20),
        side: BorderSide(color: scheme.outlineVariant.withValues(alpha: 0.45)),
      ),
    ),
    filledButtonTheme: FilledButtonThemeData(
      style: ButtonStyle(
        backgroundColor: accentFill == null
            ? null
            : WidgetStateProperty.resolveWith(
                (states) =>
                    states.contains(WidgetState.disabled) ? null : accentFill,
              ),
        foregroundColor: accentInk == null
            ? null
            : WidgetStateProperty.resolveWith(
                (states) =>
                    states.contains(WidgetState.disabled) ? null : accentInk,
              ),
        minimumSize: const WidgetStatePropertyAll(buttonSize),
        padding: const WidgetStatePropertyAll(
          EdgeInsets.symmetric(horizontal: 16),
        ),
        textStyle: WidgetStatePropertyAll(typography.labelLarge),
        animationDuration: buttonMotion,
        shape: buttonShape,
      ),
    ),
    outlinedButtonTheme: OutlinedButtonThemeData(
      style: ButtonStyle(
        foregroundColor: WidgetStatePropertyAll(actionInk),
        side: WidgetStatePropertyAll(BorderSide(color: scheme.outline)),
        minimumSize: const WidgetStatePropertyAll(buttonSize),
        padding: const WidgetStatePropertyAll(
          EdgeInsets.symmetric(horizontal: 16),
        ),
        textStyle: WidgetStatePropertyAll(typography.labelLarge),
        animationDuration: buttonMotion,
        shape: buttonShape,
      ),
    ),
    textButtonTheme: TextButtonThemeData(
      style: ButtonStyle(
        foregroundColor: WidgetStatePropertyAll(actionInk),
        minimumSize: const WidgetStatePropertyAll(buttonSize),
        textStyle: WidgetStatePropertyAll(typography.labelLarge),
        shape: WidgetStatePropertyAll(rounded(20)),
      ),
    ),
    iconButtonTheme: IconButtonThemeData(
      style: IconButton.styleFrom(minimumSize: const Size(48, 48)),
    ),
    inputDecorationTheme: InputDecorationTheme(
      border: OutlineInputBorder(borderRadius: BorderRadius.circular(12)),
      enabledBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(12),
        borderSide: BorderSide(color: scheme.outline),
      ),
      focusedBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(12),
        borderSide: BorderSide(color: actionInk, width: 2),
      ),
      filled: true,
      fillColor: scheme.surfaceContainerHighest.withValues(alpha: 0.35),
    ),
    chipTheme: ChipThemeData(
      labelStyle: typography.labelLarge!.copyWith(
        color: WidgetStateColor.resolveWith(
          (states) => states.contains(WidgetState.disabled)
              ? scheme.onSurface.withValues(alpha: .38)
              : states.contains(WidgetState.selected)
              ? (accentFill == null
                    ? scheme.onSecondaryContainer
                    : scheme.onPrimaryContainer)
              : scheme.onSurfaceVariant,
        ),
      ),
      checkmarkColor: accentFill == null
          ? scheme.onSecondaryContainer
          : scheme.onPrimaryContainer,
      selectedColor: accentFill == null
          ? scheme.secondaryContainer
          : scheme.primaryContainer,
      secondarySelectedColor: accentFill == null
          ? scheme.secondaryContainer
          : scheme.primaryContainer,
      shape: rounded(M3Shape.small),
      side: BorderSide(color: scheme.outlineVariant),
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
