// RadioListTile.groupValue/onChanged remain supported on Flutter 3.x.
// ignore_for_file: deprecated_member_use
import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../app/theme/app_theme.dart';
import '../../../core/storage/app_settings.dart';
import '../../../shared/widgets/ui_components.dart';

/// Base class for settings screens: keeps updates in one place.
abstract class SettingsScreenBase extends StatelessWidget {
  const SettingsScreenBase({super.key, required this.title});

  final String title;

  Future<void> update(
    BuildContext context,
    AppSettings Function(AppSettings current) change,
  ) async {
    final controller = AppControllerScope.of(context);
    final saved = await controller.updateSettings(change(controller.settings));
    if (!saved && context.mounted) {
      showAppSnackBar(
        context,
        controller.error?.nextStep ?? 'Настройка не сохранена.',
      );
    }
  }

  Widget textScaleSlider(BuildContext context, AppSettings settings) => Padding(
    padding: const EdgeInsets.symmetric(horizontal: 20),
    child: Slider(
      value: settings.textScale,
      min: 0.8,
      max: 1.6,
      divisions: 8,
      label: '${settings.textScale.toStringAsFixed(1)}×',
      onChanged: (value) =>
          update(context, (s) => s.copyWith(textScale: value)),
    ),
  );

  @override
  Widget build(BuildContext context);
}

class AppearanceScreen extends SettingsScreenBase {
  const AppearanceScreen({super.key}) : super(title: 'Оформление');

  @override
  Widget build(BuildContext context) {
    final settings = AppControllerScope.of(context).settings;
    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          const SectionHeader('Тема'),
          for (final mode in AppThemeMode.values)
            RadioListTile<AppThemeMode>(
              value: mode,
              groupValue: settings.themeMode,
              title: Text(mode.label),
              onChanged: (value) =>
                  update(context, (s) => s.copyWith(themeMode: value)),
            ),
          const SectionHeader('Цветовая палитра'),
          for (final palette in kAppPalettes)
            _PaletteOption(
              palette: palette,
              selected: settings.palette == palette,
              onTap: () => update(
                context,
                (current) => current.copyWith(palette: palette),
              ),
            ),
          if (settings.palette == AppPalette.blackWhite) ...[
            const SectionHeader('Акцент чёрно-белой темы'),
            for (final accent in AppBlackWhiteAccent.values)
              RadioListTile<AppBlackWhiteAccent>(
                value: accent,
                groupValue: settings.blackWhiteAccent,
                title: Text(accent.label),
                secondary: accent.hex == null
                    ? null
                    : Container(
                        width: 20,
                        height: 20,
                        decoration: BoxDecoration(
                          color: Color(accent.hex!),
                          shape: BoxShape.circle,
                          border: Border.all(
                            color: Theme.of(context).colorScheme.outlineVariant,
                          ),
                        ),
                      ),
                onChanged: (value) =>
                    update(context, (s) => s.copyWith(blackWhiteAccent: value)),
              ),
          ],
          SwitchListTile(
            title: const Text('Чистый чёрный фон (AMOLED)'),
            value: settings.pureBlackDark,
            onChanged: (value) => update(
              context,
              (current) => current.copyWith(pureBlackDark: value),
            ),
          ),
          SwitchListTile(
            title: const Text('Уменьшить движение'),
            value: settings.reducedMotion,
            onChanged: (value) => update(
              context,
              (current) => current.copyWith(reducedMotion: value),
            ),
          ),
          const SectionHeader('Типографика'),
          SettingsGroup(
            rows: [
              SettingsTile(
                icon: Icons.text_fields_rounded,
                title: 'Шрифт приложения',
                subtitle: settings.fontFamily.fontName,
                onTap: () => Navigator.of(context).pushNamed('/typography'),
              ),
              SettingsTile(
                icon: Icons.wallpaper_outlined,
                title: 'Фон чата',
                subtitle: 'Цвет, градиент, значки или фотография',
                onTap: () => Navigator.of(context).pushNamed('/wallpaper'),
              ),
            ],
          ),
          SettingsSwitch(
            title: 'Крупные значки',
            subtitle: 'Иконки 34 dp вместо 24 dp; текст не меняется',
            value: settings.largeTargets,
            onChanged: (value) => update(
              context,
              (current) => current.copyWith(largeTargets: value),
            ),
          ),
          const SectionHeader('Размер текста'),
          textScaleSlider(context, settings),
          const SectionHeader('Списки'),
          for (final density in ListDensity.values)
            RadioListTile<ListDensity>(
              value: density,
              groupValue: settings.density,
              title: Text(density.label),
              onChanged: (value) =>
                  update(context, (s) => s.copyWith(density: value)),
            ),
        ],
      ),
    );
  }
}

class _PaletteOption extends StatelessWidget {
  const _PaletteOption({
    required this.palette,
    required this.selected,
    required this.onTap,
  });

  final AppPalette palette;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final swatches = palettePreviewColors(palette);
    return AnimatedContainer(
      duration: MediaQuery.disableAnimationsOf(context)
          ? Durations.short2
          : Durations.short4,
      curve: Easing.standard,
      margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
      decoration: BoxDecoration(
        color: selected
            ? theme.colorScheme.secondaryContainer
            : theme.colorScheme.surfaceContainerLow,
        borderRadius: BorderRadius.circular(20),
        border: Border.all(
          color: selected
              ? theme.colorScheme.primary
              : theme.colorScheme.outlineVariant,
          width: selected ? 2 : 1,
        ),
      ),
      child: InkWell(
        borderRadius: BorderRadius.circular(20),
        onTap: onTap,
        child: Padding(
          padding: const EdgeInsets.all(14),
          child: Row(
            children: [
              Icon(
                selected ? Icons.radio_button_checked : Icons.circle_outlined,
                color: theme.colorScheme.primary,
              ),
              const SizedBox(width: 10),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(palette.label, style: theme.textTheme.titleMedium),
                    const SizedBox(height: 8),
                    Wrap(
                      spacing: 6,
                      runSpacing: 6,
                      crossAxisAlignment: WrapCrossAlignment.center,
                      children: [
                        for (final color in swatches)
                          Container(
                            width: 22,
                            height: 22,
                            decoration: BoxDecoration(
                              color: color,
                              shape: BoxShape.circle,
                              border: Border.all(
                                color: theme.colorScheme.outlineVariant,
                              ),
                            ),
                          ),
                        FilledButton.tonal(
                          onPressed: onTap,
                          style: FilledButton.styleFrom(
                            backgroundColor: selected
                                ? theme.colorScheme.primary
                                : theme.colorScheme.secondaryContainer,
                            foregroundColor: selected
                                ? theme.colorScheme.onPrimary
                                : theme.colorScheme.onSecondaryContainer,
                            minimumSize: const Size(72, 40),
                            padding: const EdgeInsets.symmetric(horizontal: 14),
                          ),
                          child: const Text('Пример'),
                        ),
                      ],
                    ),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class TypographyScreen extends SettingsScreenBase {
  const TypographyScreen({super.key}) : super(title: 'Шрифт приложения');

  @override
  Widget build(BuildContext context) {
    final settings = AppControllerScope.of(context).settings;
    final theme = Theme.of(context);
    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 8, 16, 4),
            child: Text(
              'Выберите начертание. Изменения применяются сразу ко всему приложению.',
            ),
          ),
          for (final family in AppFontFamily.values)
            AnimatedContainer(
              duration: MediaQuery.disableAnimationsOf(context)
                  ? Durations.short2
                  : Durations.short4,
              curve: Easing.standard,
              margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
              decoration: BoxDecoration(
                color: settings.fontFamily == family
                    ? theme.colorScheme.secondaryContainer
                    : theme.colorScheme.surfaceContainerLow,
                borderRadius: BorderRadius.circular(22),
                border: Border.all(
                  color: settings.fontFamily == family
                      ? theme.colorScheme.primary
                      : theme.colorScheme.outlineVariant,
                  width: settings.fontFamily == family ? 2 : 1,
                ),
              ),
              child: InkWell(
                borderRadius: BorderRadius.circular(22),
                onTap: () => update(
                  context,
                  (value) => value.copyWith(fontFamily: family),
                ),
                child: Padding(
                  padding: const EdgeInsets.all(18),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Row(
                        children: [
                          Icon(
                            settings.fontFamily == family
                                ? Icons.radio_button_checked
                                : Icons.circle_outlined,
                            color: theme.colorScheme.primary,
                          ),
                          const SizedBox(width: 10),
                          Expanded(
                            child: Wrap(
                              spacing: 8,
                              runSpacing: 2,
                              alignment: WrapAlignment.spaceBetween,
                              crossAxisAlignment: WrapCrossAlignment.center,
                              children: [
                                Text(
                                  family.label,
                                  style: theme.textTheme.titleMedium,
                                ),
                                Text(
                                  family.fontName,
                                  style: theme.textTheme.labelMedium,
                                ),
                              ],
                            ),
                          ),
                        ],
                      ),
                      const SizedBox(height: 12),
                      Text(
                        'Привет! Как проходит твой день? Ёжик уже дома.',
                        style: theme.textTheme.bodyLarge?.copyWith(
                          fontFamily: family.familyName,
                        ),
                      ),
                    ],
                  ),
                ),
              ),
            ),
        ],
      ),
    );
  }
}

class AccessibilityScreen extends SettingsScreenBase {
  const AccessibilityScreen({super.key}) : super(title: 'Доступность');

  @override
  Widget build(BuildContext context) {
    final settings = AppControllerScope.of(context).settings;
    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        children: [
          const Padding(
            padding: EdgeInsets.fromLTRB(16, 12, 16, 4),
            child: Text(
              'Интерфейс поддерживает системный масштаб текста, большие '
              'элементы управления и читает состояния через экранный диктор.',
            ),
          ),
          const SectionHeader('Масштаб текста'),
          textScaleSlider(context, settings),
          SettingsSwitch(
            title: 'Высокий контраст',
            subtitle: 'Усиливает границы и текст',
            value: settings.highContrast,
            onChanged: (v) =>
                update(context, (s) => s.copyWith(highContrast: v)),
          ),
          SettingsSwitch(
            title: 'Компактные списки',
            subtitle: 'Меньше вертикальных отступов',
            value: settings.density == ListDensity.compact,
            onChanged: (v) => update(
              context,
              (s) => s.copyWith(
                density: v ? ListDensity.compact : ListDensity.comfortable,
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class AboutScreen extends SettingsScreenBase {
  const AboutScreen({super.key}) : super(title: 'О приложении');

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        padding: const EdgeInsets.all(20),
        children: [
          Text('Cyber-Link', style: Theme.of(context).textTheme.headlineMedium),
          const SizedBox(height: 12),
          const Text(
            'Обмен сообщениями между двумя рациями Cyber-Link на частоте 433 МГц '
            'без сотовой связи и интернета. Телефон подключается к рации по Wi-Fi.',
          ),
          const SizedBox(height: 20),
          const Text(
            'Тестовая версия. Независимой проверки шифрования не было, поэтому '
            'не используйте приложение там, где от связи зависит безопасность.',
          ),
        ],
      ),
    );
  }
}
