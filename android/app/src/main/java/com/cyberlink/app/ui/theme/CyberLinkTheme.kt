package com.cyberlink.app.ui.theme

import android.os.Build
import android.provider.Settings
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.MaterialExpressiveTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.MotionScheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.cyberlink.app.R

val LocalReducedMotion = staticCompositionLocalOf { false }
val LocalCompactDensity = staticCompositionLocalOf { false }
val LocalLargeTargets = staticCompositionLocalOf { false }

enum class ThemeSeed(val key: String, val title: String, val subtitle: String) {
    Dynamic("dynamic", "Обои Material You", "Системные цвета обоев Android 12+"),
    CyberTactical("tactical", "Сириус Циан", "Тональная палитра Cyber-Link 433"),
    Ocean("ocean", "Океан", "Морская палитра Cyber-Link (#122C4F · #FBF9E4)"),
    MonoOrange("mono_orange", "Монохром · Оранжевый", "Чёрно-белая с акцентом Cyber-Link #FD6A01"),
    BaselineM3("baseline", "Material Violet", "Эталонная палитра M3 (#6750A4)"),
    ForestOps("forest", "Полевой лес", "Спокойная лесная тональная палитра"),
    AmberRescue("amber", "Янтарь SOS", "Высококонтрастная спасательная палитра"),
    NightVisionPnv("pnv", "Ночной ПНВ", "Красный спектр 0 люкс, не слепит в темноте");

    companion object {
        fun fromKey(k: String?): ThemeSeed = entries.firstOrNull { it.key == k } ?: Dynamic
    }
}

enum class AppFontChoice(val key: String, val label: String, val subtitle: String) {
    RobotoFlex("roboto_flex", "Современный", "Roboto Flex"),
    Manrope("manrope", "Тонкий", "Manrope"),
    Lora("lora", "С засечками", "Lora");

    companion object {
        fun fromKey(k: String?): AppFontChoice = entries.firstOrNull { it.key == k } ?: RobotoFlex
    }
}

enum class AutoLockTimeout(val key: String, val label: String, val seconds: Int) {
    Immediate("immediate", "Сразу", 0),
    Sec30("30s", "30 сек", 30),
    Min1("1m", "1 мин", 60),
    Min5("5m", "5 мин", 300),
    Manual("manual", "Вручную", -1);

    companion object {
        fun fromKey(k: String?): AutoLockTimeout = entries.firstOrNull { it.key == k } ?: Min5
    }
}

fun fontFamilyFor(choice: AppFontChoice): FontFamily = when (choice) {
    AppFontChoice.RobotoFlex -> FontFamily(
        Font(R.font.roboto_flex, FontWeight.Normal),
        Font(R.font.roboto_flex, FontWeight.Medium),
        Font(R.font.roboto_flex, FontWeight.SemiBold),
        Font(R.font.roboto_flex, FontWeight.Bold),
    )
    AppFontChoice.Manrope -> FontFamily(
        Font(R.font.manrope_variable, FontWeight.Normal),
        Font(R.font.manrope_variable, FontWeight.Medium),
        Font(R.font.manrope_variable, FontWeight.SemiBold),
        Font(R.font.manrope_variable, FontWeight.Bold),
    )
    AppFontChoice.Lora -> FontFamily(
        Font(R.font.lora_variable, FontWeight.Normal),
        Font(R.font.lora_variable, FontWeight.Medium),
        Font(R.font.lora_variable, FontWeight.SemiBold),
        Font(R.font.lora_variable, FontWeight.Bold),
    )
}

fun typographyFor(choice: AppFontChoice, scale: Float = 1f): Typography {
    val s = scale.coerceIn(0.85f, 1.35f)
    val family = fontFamilyFor(choice)
    fun TextStyle.scaled(): TextStyle = copy(
        fontFamily = family,
        fontSize = (fontSize.value * s).sp,
        lineHeight = (lineHeight.value * s).sp,
    )
    return Typography(
        displayLarge = CyberLinkTypography.displayLarge.scaled(),
        displayMedium = CyberLinkTypography.displayMedium.scaled(),
        displaySmall = CyberLinkTypography.displaySmall.scaled(),
        headlineLarge = CyberLinkTypography.headlineLarge.scaled(),
        headlineMedium = CyberLinkTypography.headlineMedium.scaled(),
        headlineSmall = CyberLinkTypography.headlineSmall.scaled(),
        titleLarge = CyberLinkTypography.titleLarge.scaled(),
        titleMedium = CyberLinkTypography.titleMedium.scaled(),
        titleSmall = CyberLinkTypography.titleSmall.scaled(),
        bodyLarge = CyberLinkTypography.bodyLarge.scaled(),
        bodyMedium = CyberLinkTypography.bodyMedium.scaled(),
        bodySmall = CyberLinkTypography.bodySmall.scaled(),
        labelLarge = CyberLinkTypography.labelLarge.scaled(),
        labelMedium = CyberLinkTypography.labelMedium.scaled(),
        labelSmall = CyberLinkTypography.labelSmall.scaled(),
    )
}

enum class DarkPreference(val key: String, val label: String) {
    System("system", "Системная"),
    Dark("dark", "Тёмная"),
    Light("light", "Светлая");

    companion object {
        fun fromKey(k: String?): DarkPreference = entries.firstOrNull { it.key == k } ?: System
    }
}

/** Material 3 Expressive corner radius scale. */
object ExpressiveCorner {
    val None = 0.dp
    val ExtraSmall = 4.dp
    val Small = 8.dp
    val Medium = 12.dp
    val Large = 16.dp
    val LargeIncreased = 20.dp
    val ExtraLarge = 28.dp
    val ExtraLargeIncreased = 32.dp
    val ExtraExtraLarge = 48.dp
}

val CyberLinkShapes = Shapes(
    extraSmall = RoundedCornerShape(ExpressiveCorner.ExtraSmall),
    small = RoundedCornerShape(ExpressiveCorner.Small),
    medium = RoundedCornerShape(ExpressiveCorner.Medium),
    large = RoundedCornerShape(ExpressiveCorner.Large),
    extraLarge = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
)

/** Material 3 15-style typography scale. */
val CyberLinkTypography = Typography(
    displayLarge = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 57.sp, lineHeight = 64.sp, letterSpacing = (-0.25).sp),
    displayMedium = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 45.sp, lineHeight = 52.sp, letterSpacing = 0.sp),
    displaySmall = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 36.sp, lineHeight = 44.sp, letterSpacing = 0.sp),
    headlineLarge = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 32.sp, lineHeight = 40.sp, letterSpacing = 0.sp),
    headlineMedium = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 28.sp, lineHeight = 36.sp, letterSpacing = 0.sp),
    headlineSmall = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 24.sp, lineHeight = 32.sp, letterSpacing = 0.sp),
    titleLarge = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 22.sp, lineHeight = 28.sp, letterSpacing = 0.sp),
    titleMedium = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Medium, fontSize = 16.sp, lineHeight = 24.sp, letterSpacing = 0.15.sp),
    titleSmall = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Medium, fontSize = 14.sp, lineHeight = 20.sp, letterSpacing = 0.1.sp),
    bodyLarge = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 16.sp, lineHeight = 24.sp, letterSpacing = 0.5.sp),
    bodyMedium = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 14.sp, lineHeight = 20.sp, letterSpacing = 0.25.sp),
    bodySmall = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Normal, fontSize = 12.sp, lineHeight = 16.sp, letterSpacing = 0.4.sp),
    labelLarge = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Medium, fontSize = 14.sp, lineHeight = 20.sp, letterSpacing = 0.1.sp),
    labelMedium = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Medium, fontSize = 12.sp, lineHeight = 16.sp, letterSpacing = 0.5.sp),
    labelSmall = TextStyle(fontFamily = FontFamily.SansSerif, fontWeight = FontWeight.Medium, fontSize = 11.sp, lineHeight = 16.sp, letterSpacing = 0.5.sp),
)

/** Emphasized weight helper (400 -> 500, 500 -> 700). */
fun TextStyle.emphasized(): TextStyle = copy(
    fontWeight = if ((fontWeight?.weight ?: 400) >= 500) FontWeight.Bold else FontWeight.Medium,
)

fun TextStyle.tabular(): TextStyle = copy(fontFeatureSettings = "tnum")

// Material 3 baseline color scheme (#6750A4)
val BaselineLightColors = lightColorScheme(
    primary = Color(0xFF6750A4),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFEADDFF),
    onPrimaryContainer = Color(0xFF21005D),
    secondary = Color(0xFF625B71),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFE8DEF8),
    onSecondaryContainer = Color(0xFF1D192B),
    tertiary = Color(0xFF7D5260),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFFFD8E4),
    onTertiaryContainer = Color(0xFF31111D),
    error = Color(0xFFB3261E),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFF9DEDC),
    onErrorContainer = Color(0xFF410E0B),
    background = Color(0xFFFEF7FF),
    onBackground = Color(0xFF1D1B20),
    surface = Color(0xFFFEF7FF),
    onSurface = Color(0xFF1D1B20),
    surfaceVariant = Color(0xFFE7E0EC),
    onSurfaceVariant = Color(0xFF49454F),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF7F2FA),
    surfaceContainer = Color(0xFFF3EDF7),
    surfaceContainerHigh = Color(0xFFECE6F0),
    surfaceContainerHighest = Color(0xFFE6E0E9),
    outline = Color(0xFF79747E),
    outlineVariant = Color(0xFFCAC4D0),
    inverseSurface = Color(0xFF322F35),
    inverseOnSurface = Color(0xFFF5EFF7),
    inversePrimary = Color(0xFFD0BCFF),
)

val BaselineDarkColors = darkColorScheme(
    primary = Color(0xFFD0BCFF),
    onPrimary = Color(0xFF381E72),
    primaryContainer = Color(0xFF4F378B),
    onPrimaryContainer = Color(0xFFEADDFF),
    secondary = Color(0xFFCCC2DC),
    onSecondary = Color(0xFF332D41),
    secondaryContainer = Color(0xFF4A4458),
    onSecondaryContainer = Color(0xFFE8DEF8),
    tertiary = Color(0xFFEFB8C8),
    onTertiary = Color(0xFF492532),
    tertiaryContainer = Color(0xFF633B48),
    onTertiaryContainer = Color(0xFFFFD8E4),
    error = Color(0xFFF2B8B5),
    onError = Color(0xFF601410),
    errorContainer = Color(0xFF8C1D18),
    onErrorContainer = Color(0xFFF9DEDC),
    background = Color(0xFF141218),
    onBackground = Color(0xFFE6E0E9),
    surface = Color(0xFF141218),
    onSurface = Color(0xFFE6E0E9),
    surfaceVariant = Color(0xFF49454F),
    onSurfaceVariant = Color(0xFFCAC4D0),
    surfaceContainerLowest = Color(0xFF0F0D13),
    surfaceContainerLow = Color(0xFF1D1B20),
    surfaceContainer = Color(0xFF211F26),
    surfaceContainerHigh = Color(0xFF2B2930),
    surfaceContainerHighest = Color(0xFF36343B),
    outline = Color(0xFF938F99),
    outlineVariant = Color(0xFF49454F),
    inverseSurface = Color(0xFFE6E0E9),
    inverseOnSurface = Color(0xFF322F35),
    inversePrimary = Color(0xFF6750A4),
)

val CyberTacticalLightColors = lightColorScheme(
    primary = Color(0xFF006480),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFBBE9FF),
    onPrimaryContainer = Color(0xFF001F29),
    secondary = Color(0xFF4C616B),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFCFE6F1),
    onSecondaryContainer = Color(0xFF071E26),
    tertiary = Color(0xFF5B5B7E),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFE1E0FF),
    onTertiaryContainer = Color(0xFF171837),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFF6FAFD),
    onBackground = Color(0xFF171C1F),
    surface = Color(0xFFF6FAFD),
    onSurface = Color(0xFF171C1F),
    surfaceVariant = Color(0xFFDCE4E8),
    onSurfaceVariant = Color(0xFF40484C),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF0F4F7),
    surfaceContainer = Color(0xFFEAEFF2),
    surfaceContainerHigh = Color(0xFFE4E9EC),
    surfaceContainerHighest = Color(0xFFDFE3E6),
    outline = Color(0xFF70787D),
    outlineVariant = Color(0xFFC0C8CC),
    inverseSurface = Color(0xFF2C3134),
    inverseOnSurface = Color(0xFFEDF1F4),
    inversePrimary = Color(0xFF6FD4FF),
)

val CyberTacticalDarkColors = darkColorScheme(
    primary = Color(0xFF6FD4FF),
    onPrimary = Color(0xFF003545),
    primaryContainer = Color(0xFF004D64),
    onPrimaryContainer = Color(0xFFBBE9FF),
    secondary = Color(0xFFB3CAD5),
    onSecondary = Color(0xFF1E333C),
    secondaryContainer = Color(0xFF354A53),
    onSecondaryContainer = Color(0xFFCFE6F1),
    tertiary = Color(0xFFC4C3EB),
    onTertiary = Color(0xFF2D2D4D),
    tertiaryContainer = Color(0xFF434465),
    onTertiaryContainer = Color(0xFFE1E0FF),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF0F1417),
    onBackground = Color(0xFFDFE3E6),
    surface = Color(0xFF0F1417),
    onSurface = Color(0xFFDFE3E6),
    surfaceVariant = Color(0xFF40484C),
    onSurfaceVariant = Color(0xFFC0C8CC),
    surfaceContainerLowest = Color(0xFF0A0F12),
    surfaceContainerLow = Color(0xFF171C1F),
    surfaceContainer = Color(0xFF1B2023),
    surfaceContainerHigh = Color(0xFF252B2E),
    surfaceContainerHighest = Color(0xFF303639),
    outline = Color(0xFF8A9296),
    outlineVariant = Color(0xFF40484C),
    inverseSurface = Color(0xFFDFE3E6),
    inverseOnSurface = Color(0xFF2C3134),
    inversePrimary = Color(0xFF006480),
)

val ForestOpsLightColors = lightColorScheme(
    primary = Color(0xFF2B6A45),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFAFF2C3),
    onPrimaryContainer = Color(0xFF00210E),
    secondary = Color(0xFF4F6354),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFD2E8D6),
    onSecondaryContainer = Color(0xFF0D1F14),
    tertiary = Color(0xFF3A6470),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFBEEAF7),
    onTertiaryContainer = Color(0xFF001F27),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFF6FBF4),
    onBackground = Color(0xFF181D19),
    surface = Color(0xFFF6FBF4),
    onSurface = Color(0xFF181D19),
    surfaceVariant = Color(0xFFDDE5DC),
    onSurfaceVariant = Color(0xFF414942),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF0F5EE),
    surfaceContainer = Color(0xFFEAEFE8),
    surfaceContainerHigh = Color(0xFFE5EAE3),
    surfaceContainerHighest = Color(0xFFDFE4DD),
    outline = Color(0xFF717971),
    outlineVariant = Color(0xFFC1C9C0),
    inverseSurface = Color(0xFF2C322D),
    inverseOnSurface = Color(0xFFEDF2EB),
    inversePrimary = Color(0xFF93D5A8),
)

val ForestOpsDarkColors = darkColorScheme(
    primary = Color(0xFF93D5A8),
    onPrimary = Color(0xFF00391D),
    primaryContainer = Color(0xFF0D512F),
    onPrimaryContainer = Color(0xFFAFF2C3),
    secondary = Color(0xFFB6CCBA),
    onSecondary = Color(0xFF223528),
    secondaryContainer = Color(0xFF384B3D),
    onSecondaryContainer = Color(0xFFD2E8D6),
    tertiary = Color(0xFFA2CDDA),
    onTertiary = Color(0xFF023641),
    tertiaryContainer = Color(0xFF214C58),
    onTertiaryContainer = Color(0xFFBEEAF7),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF101511),
    onBackground = Color(0xFFDFE4DD),
    surface = Color(0xFF101511),
    onSurface = Color(0xFFDFE4DD),
    surfaceVariant = Color(0xFF414942),
    onSurfaceVariant = Color(0xFFC1C9C0),
    surfaceContainerLowest = Color(0xFF0A0F0B),
    surfaceContainerLow = Color(0xFF181D19),
    surfaceContainer = Color(0xFF1C211D),
    surfaceContainerHigh = Color(0xFF262B27),
    surfaceContainerHighest = Color(0xFF313632),
    outline = Color(0xFF8B938B),
    outlineVariant = Color(0xFF414942),
    inverseSurface = Color(0xFFDFE4DD),
    inverseOnSurface = Color(0xFF2C322D),
    inversePrimary = Color(0xFF2B6A45),
)

/** 0-lux Night Vision monochrome red palette preserving scotopic dark adaptation while keeping >= 4.5:1 text contrast. */
val NightVisionPnvColors = darkColorScheme(
    primary = Color(0xFFFF5A4F),
    onPrimary = Color(0xFF140000),
    primaryContainer = Color(0xFF4A0704),
    onPrimaryContainer = Color(0xFFFF8F85),
    secondary = Color(0xFFE8665D),
    onSecondary = Color(0xFF140000),
    secondaryContainer = Color(0xFF360503),
    onSecondaryContainer = Color(0xFFFF8C82),
    tertiary = Color(0xFFFF7A6B),
    onTertiary = Color(0xFF140000),
    tertiaryContainer = Color(0xFF3F0604),
    onTertiaryContainer = Color(0xFFFF968C),
    error = Color(0xFFFF5247),
    onError = Color(0xFF140000),
    errorContainer = Color(0xFF540502),
    onErrorContainer = Color(0xFFFF948C),
    background = Color(0xFF050000),
    onBackground = Color(0xFFFF6D63),
    surface = Color(0xFF050000),
    onSurface = Color(0xFFFF6D63),
    surfaceVariant = Color(0xFF240302),
    onSurfaceVariant = Color(0xFFD9584E),
    surfaceContainerLowest = Color(0xFF030000),
    surfaceContainerLow = Color(0xFF0E0101),
    surfaceContainer = Color(0xFF160201),
    surfaceContainerHigh = Color(0xFF210302),
    surfaceContainerHighest = Color(0xFF2B0503),
    outline = Color(0xFFA6362E),
    outlineVariant = Color(0xFF4A100C),
    inverseSurface = Color(0xFFFF6D63),
    inverseOnSurface = Color(0xFF120000),
    inversePrimary = Color(0xFF6E0A05),
)

val AmberRescueLightColors = lightColorScheme(
    primary = Color(0xFF984700),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFFFDBC8),
    onPrimaryContainer = Color(0xFF321300),
    secondary = Color(0xFF755848),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFFFDBC8),
    onSecondaryContainer = Color(0xFF2B170A),
    tertiary = Color(0xFF5F6235),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFE5E7AE),
    onTertiaryContainer = Color(0xFF1C1D00),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFFFF8F5),
    onBackground = Color(0xFF221A15),
    surface = Color(0xFFFFF8F5),
    onSurface = Color(0xFF221A15),
    surfaceVariant = Color(0xFFF4DED3),
    onSurfaceVariant = Color(0xFF52443C),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFFFF1EA),
    surfaceContainer = Color(0xFFFAEBE3),
    surfaceContainerHigh = Color(0xFFF4E5DD),
    surfaceContainerHighest = Color(0xFFEEE0D8),
    outline = Color(0xFF85746B),
    outlineVariant = Color(0xFFD7C2B8),
    inverseSurface = Color(0xFF382E29),
    inverseOnSurface = Color(0xFFFFEDE5),
    inversePrimary = Color(0xFFFFB68A),
)

val AmberRescueDarkColors = darkColorScheme(
    primary = Color(0xFFFFB68A),
    onPrimary = Color(0xFF522300),
    primaryContainer = Color(0xFF743400),
    onPrimaryContainer = Color(0xFFFFDBC8),
    secondary = Color(0xFFE5BFA8),
    onSecondary = Color(0xFF432B1D),
    secondaryContainer = Color(0xFF5B4132),
    onSecondaryContainer = Color(0xFFFFDBC8),
    tertiary = Color(0xFFC8CA95),
    onTertiary = Color(0xFF31330C),
    tertiaryContainer = Color(0xFF474A20),
    onTertiaryContainer = Color(0xFFE5E7AE),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF19120E),
    onBackground = Color(0xFFEEE0D8),
    surface = Color(0xFF19120E),
    onSurface = Color(0xFFEEE0D8),
    surfaceVariant = Color(0xFF52443C),
    onSurfaceVariant = Color(0xFFD7C2B8),
    surfaceContainerLowest = Color(0xFF130D09),
    surfaceContainerLow = Color(0xFF221A15),
    surfaceContainer = Color(0xFF261E19),
    surfaceContainerHigh = Color(0xFF312823),
    surfaceContainerHighest = Color(0xFF3D332E),
    outline = Color(0xFF9F8D84),
    outlineVariant = Color(0xFF52443C),
    inverseSurface = Color(0xFFEEE0D8),
    inverseOnSurface = Color(0xFF382E29),
    inversePrimary = Color(0xFF984700),
)

/** Ocean palette (#122C4F / #FBF9E4 / #5B88B2), calibrated for WCAG >= 4.5:1 on every pair. */
val OceanLightColors = lightColorScheme(
    primary = Color(0xFF122C4F),
    onPrimary = Color(0xFFFBF9E4),
    primaryContainer = Color(0xFFD3E4F8),
    onPrimaryContainer = Color(0xFF0A1D36),
    secondary = Color(0xFF2B577E),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFD6E4F3),
    onSecondaryContainer = Color(0xFF0D2238),
    tertiary = Color(0xFF1B1B1B),
    onTertiary = Color(0xFFFBF9E4),
    tertiaryContainer = Color(0xFFE6E3CC),
    onTertiaryContainer = Color(0xFF1A190E),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFFBF9E4),
    onBackground = Color(0xFF122C4F),
    surface = Color(0xFFFBF9E4),
    onSurface = Color(0xFF122C4F),
    surfaceVariant = Color(0xFFDCE3EC),
    onSurfaceVariant = Color(0xFF3B4958),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF5F3DD),
    surfaceContainer = Color(0xFFEEEBD5),
    surfaceContainerHigh = Color(0xFFE7E4CE),
    surfaceContainerHighest = Color(0xFFE0DDC7),
    outline = Color(0xFF6B7989),
    outlineVariant = Color(0xFFBCC7D4),
    inverseSurface = Color(0xFF122C4F),
    inverseOnSurface = Color(0xFFFBF9E4),
    inversePrimary = Color(0xFF8AB8E6),
)

val OceanDarkColors = darkColorScheme(
    primary = Color(0xFF8AB8E6),
    onPrimary = Color(0xFF071A30),
    primaryContainer = Color(0xFF1E446E),
    onPrimaryContainer = Color(0xFFFBF9E4),
    secondary = Color(0xFFFBF9E4),
    onSecondary = Color(0xFF122C4F),
    secondaryContainer = Color(0xFF233E63),
    onSecondaryContainer = Color(0xFFFBF9E4),
    tertiary = Color(0xFFD8D5BE),
    onTertiary = Color(0xFF1C1B10),
    tertiaryContainer = Color(0xFF323946),
    onTertiaryContainer = Color(0xFFFBF9E4),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF0D213C),
    onBackground = Color(0xFFFBF9E4),
    surface = Color(0xFF122C4F),
    onSurface = Color(0xFFFBF9E4),
    surfaceVariant = Color(0xFF284366),
    onSurfaceVariant = Color(0xFFD2DFEE),
    surfaceContainerLowest = Color(0xFF08172B),
    surfaceContainerLow = Color(0xFF102747),
    surfaceContainer = Color(0xFF17345B),
    surfaceContainerHigh = Color(0xFF1E3D68),
    surfaceContainerHighest = Color(0xFF264775),
    outline = Color(0xFF8CA2BC),
    outlineVariant = Color(0xFF334E73),
    inverseSurface = Color(0xFFFBF9E4),
    inverseOnSurface = Color(0xFF122C4F),
    inversePrimary = Color(0xFF122C4F),
)

/** Monochrome Black & White + Cyber-Link Orange (#FD6A01) palette. */
val MonoOrangeLightColors = lightColorScheme(
    primary = Color(0xFFB34700),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFFFDCC7),
    onPrimaryContainer = Color(0xFF331100),
    secondary = Color(0xFF141414),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFE6E6E6),
    onSecondaryContainer = Color(0xFF111111),
    tertiary = Color(0xFF000000),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFEBEBEB),
    onTertiaryContainer = Color(0xFF111111),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFFFFFFF),
    onBackground = Color(0xFF000000),
    surface = Color(0xFFFFFFFF),
    onSurface = Color(0xFF000000),
    surfaceVariant = Color(0xFFE5E5E5),
    onSurfaceVariant = Color(0xFF333333),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF7F7F7),
    surfaceContainer = Color(0xFFF0F0F0),
    surfaceContainerHigh = Color(0xFFE8E8E8),
    surfaceContainerHighest = Color(0xFFE0E0E0),
    outline = Color(0xFF666666),
    outlineVariant = Color(0xFFC8C8C8),
    inverseSurface = Color(0xFF121212),
    inverseOnSurface = Color(0xFFFFFFFF),
    inversePrimary = Color(0xFFFD6A01),
)

val MonoOrangeDarkColors = darkColorScheme(
    primary = Color(0xFFFD6A01),
    onPrimary = Color(0xFF000000),
    primaryContainer = Color(0xFF5A2200),
    onPrimaryContainer = Color(0xFFFFDBCA),
    secondary = Color(0xFFFFFFFF),
    onSecondary = Color(0xFF000000),
    secondaryContainer = Color(0xFF262626),
    onSecondaryContainer = Color(0xFFFFFFFF),
    tertiary = Color(0xFFFF9E5E),
    onTertiary = Color(0xFF1F0900),
    tertiaryContainer = Color(0xFF3A1D0B),
    onTertiaryContainer = Color(0xFFFFDBCA),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF000000),
    onBackground = Color(0xFFFFFFFF),
    surface = Color(0xFF080808),
    onSurface = Color(0xFFFFFFFF),
    surfaceVariant = Color(0xFF2B2B2B),
    onSurfaceVariant = Color(0xFFD9D9D9),
    surfaceContainerLowest = Color(0xFF000000),
    surfaceContainerLow = Color(0xFF111111),
    surfaceContainer = Color(0xFF181818),
    surfaceContainerHigh = Color(0xFF222222),
    surfaceContainerHighest = Color(0xFF2C2C2C),
    outline = Color(0xFF949494),
    outlineVariant = Color(0xFF424242),
    inverseSurface = Color(0xFFFFFFFF),
    inverseOnSurface = Color(0xFF000000),
    inversePrimary = Color(0xFFB34700),
)

fun applyPureBlackSurface(scheme: ColorScheme): ColorScheme = scheme.copy(
    background = Color(0xFF000000),
    surface = Color(0xFF000000),
    surfaceContainerLowest = Color(0xFF000000),
    surfaceContainerLow = Color(0xFF0B0D10),
    surfaceContainer = Color(0xFF121519),
    surfaceContainerHigh = Color(0xFF1A1E24),
    surfaceContainerHighest = Color(0xFF242930),
)

fun applyHighContrast(scheme: ColorScheme, darkTheme: Boolean): ColorScheme = if (darkTheme) {
    scheme.copy(
        onBackground = Color(0xFFFFFFFF),
        onSurface = Color(0xFFFFFFFF),
        onSurfaceVariant = Color(0xFFE6ECF2),
        outline = Color(0xFFD0D7DF),
        outlineVariant = Color(0xFF8C96A2),
    )
} else {
    scheme.copy(
        onBackground = Color(0xFF000000),
        onSurface = Color(0xFF000000),
        onSurfaceVariant = Color(0xFF1C2026),
        outline = Color(0xFF3A414A),
        outlineVariant = Color(0xFF6B737E),
    )
}

fun staticColorSchemeFor(seed: ThemeSeed, darkTheme: Boolean, pureBlackDark: Boolean = false): ColorScheme {
    val base = when (seed) {
        ThemeSeed.NightVisionPnv -> NightVisionPnvColors
        ThemeSeed.Ocean -> if (darkTheme) OceanDarkColors else OceanLightColors
        ThemeSeed.MonoOrange -> if (darkTheme) MonoOrangeDarkColors else MonoOrangeLightColors
        ThemeSeed.BaselineM3 -> if (darkTheme) BaselineDarkColors else BaselineLightColors
        ThemeSeed.ForestOps -> if (darkTheme) ForestOpsDarkColors else ForestOpsLightColors
        ThemeSeed.AmberRescue -> if (darkTheme) AmberRescueDarkColors else AmberRescueLightColors
        ThemeSeed.CyberTactical, ThemeSeed.Dynamic -> if (darkTheme) CyberTacticalDarkColors else CyberTacticalLightColors
    }
    return if (pureBlackDark && darkTheme && seed != ThemeSeed.NightVisionPnv) applyPureBlackSurface(base) else base
}

val supportsMaterialYouWallpaper: Boolean
    get() = Build.VERSION.SDK_INT >= Build.VERSION_CODES.S

/** WCAG 2.1 contrast ratio between two opaque colors (1.0 .. 21.0). */
fun contrastRatio(a: Color, b: Color): Float {
    val la = a.luminance() + 0.05f
    val lb = b.luminance() + 0.05f
    return maxOf(la, lb) / minOf(la, lb)
}

/**
 * Root theme using MaterialExpressiveTheme with MotionScheme.standard().
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun CyberLinkTheme(
    seed: ThemeSeed = ThemeSeed.Dynamic,
    darkPreference: DarkPreference = DarkPreference.System,
    pureBlackDark: Boolean = false,
    reducedMotionOverride: Boolean = false,
    fontChoice: AppFontChoice = AppFontChoice.RobotoFlex,
    textScale: Float = 1.0f,
    compactDensity: Boolean = false,
    largeTargets: Boolean = false,
    highContrast: Boolean = false,
    content: @Composable () -> Unit,
) {
    val systemDark = isSystemInDarkTheme()
    val useDark = when {
        seed == ThemeSeed.NightVisionPnv -> true
        darkPreference == DarkPreference.Dark -> true
        darkPreference == DarkPreference.Light -> false
        else -> systemDark
    }
    val context = LocalContext.current
    val systemReduced = runCatching {
        Settings.Global.getFloat(context.contentResolver, Settings.Global.ANIMATOR_DURATION_SCALE, 1f) == 0f
    }.getOrDefault(false)
    val baseScheme = when {
        seed == ThemeSeed.Dynamic && supportsMaterialYouWallpaper ->
            if (useDark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
        else -> staticColorSchemeFor(seed, useDark, pureBlackDark = false)
    }
    val darkAdjusted = if (pureBlackDark && useDark && seed != ThemeSeed.NightVisionPnv) {
        applyPureBlackSurface(baseScheme)
    } else {
        baseScheme
    }
    val scheme = if (highContrast && seed != ThemeSeed.NightVisionPnv) {
        applyHighContrast(darkAdjusted, useDark)
    } else {
        darkAdjusted
    }
    val resolvedTypography = typographyFor(fontChoice, textScale)

    CompositionLocalProvider(
        LocalReducedMotion provides (systemReduced || reducedMotionOverride),
        LocalCompactDensity provides compactDensity,
        LocalLargeTargets provides largeTargets,
    ) {
        MaterialExpressiveTheme(
            colorScheme = scheme,
            shapes = CyberLinkShapes,
            typography = resolvedTypography,
            motionScheme = MotionScheme.standard(),
            content = content,
        )
    }
}

/**
 * Scoped M3 Expressive motion subtree for deliberate hero moments only
 * (pairing hero, passcode lock, SOS slider, compass needle, hero FAB).
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun HeroExpressiveScope(content: @Composable () -> Unit) {
    MaterialTheme(
        motionScheme = MotionScheme.expressive(),
        content = content,
    )
}
