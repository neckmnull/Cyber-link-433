import 'package:flutter/material.dart';
import 'package:image_picker/image_picker.dart';

import '../../../app/state/app_controller.dart';
import '../../../app/theme/app_theme.dart';
import '../../../core/storage/app_settings.dart';
import '../../../shared/widgets/wallpaper_background.dart';
import '../../../shared/widgets/ui_components.dart';

class WallpaperScreenArgs {
  const WallpaperScreenArgs({this.conversationId});

  final String? conversationId;
}

class _WallpaperOption {
  const _WallpaperOption(this.title, this.wallpaper);
  final String title;
  final ChatWallpaper wallpaper;
}

const _solidOptions = <_WallpaperOption>[
  _WallpaperOption('Без фона', ChatWallpaper.defaultWallpaper()),
  _WallpaperOption(
    'Серо-голубой',
    ChatWallpaper(
      id: 'solid-blue',
      kind: WallpaperKind.solid,
      colors: [0xFFD3DCE5],
    ),
  ),
  _WallpaperOption(
    'Песочный',
    ChatWallpaper(
      id: 'solid-cream',
      kind: WallpaperKind.solid,
      colors: [0xFFE3DDCF],
    ),
  ),
  _WallpaperOption(
    'Оливковый',
    ChatWallpaper(
      id: 'solid-mint',
      kind: WallpaperKind.solid,
      colors: [0xFFD0D6C6],
    ),
  ),
  _WallpaperOption(
    'Тёмно-синий',
    ChatWallpaper(
      id: 'solid-navy',
      kind: WallpaperKind.solid,
      colors: [0xFF18283F],
    ),
  ),
  _WallpaperOption(
    'Графит',
    ChatWallpaper(
      id: 'solid-charcoal',
      kind: WallpaperKind.solid,
      colors: [0xFF282A30],
    ),
  ),
];

const _patternOptions = <_WallpaperOption>[
  _WallpaperOption(
    'Точки',
    ChatWallpaper(
      id: 'pattern-dots',
      kind: WallpaperKind.pattern,
      colors: [0xFFD3DCE5],
      pattern: 'dots',
    ),
  ),
  _WallpaperOption(
    'Сетка',
    ChatWallpaper(
      id: 'pattern-geometry',
      kind: WallpaperKind.pattern,
      colors: [0xFFE3DDCF],
      pattern: 'geometry',
    ),
  ),
  _WallpaperOption(
    'Волны',
    ChatWallpaper(
      id: 'pattern-waves',
      kind: WallpaperKind.pattern,
      colors: [0xFFD0D6C6],
      pattern: 'waves',
    ),
  ),
];

class WallpaperScreen extends StatefulWidget {
  const WallpaperScreen({super.key, this.conversationId});

  final String? conversationId;

  @override
  State<WallpaperScreen> createState() => _WallpaperScreenState();
}

class _WallpaperScreenState extends State<WallpaperScreen> {
  late ChatWallpaper _draft;
  bool _savingPhoto = false;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final settings = AppControllerScope.of(context).settings;
    _draft = settings.wallpaperFor(widget.conversationId ?? '');
  }

  Future<void> _pickPhoto() async {
    final controller = AppControllerScope.of(context);
    try {
      final file = await ImagePicker().pickImage(
        source: ImageSource.gallery,
        maxWidth: 1600,
        maxHeight: 1600,
        imageQuality: 82,
      );
      if (file == null || !mounted) return;
      setState(() => _savingPhoto = true);
      final wallpaper = await controller.saveWallpaperPhoto(
        await file.readAsBytes(),
      );
      if (!mounted) return;
      setState(() {
        _draft = wallpaper;
        _savingPhoto = false;
      });
    } catch (_) {
      if (!mounted) return;
      setState(() => _savingPhoto = false);
      showAppSnackBar(
        context,
        'Не удалось открыть фотографию. Проверьте разрешение галереи.',
      );
    }
  }

  Future<void> _apply() async {
    final controller = AppControllerScope.of(context);
    if (widget.conversationId == null) {
      await controller.setDefaultWallpaper(_draft);
    } else {
      await controller.setConversationWallpaper(widget.conversationId!, _draft);
    }
    if (!mounted) return;
    showAppSnackBar(context, 'Фон чата изменён.');
    Navigator.of(context).pop();
  }

  Future<void> _reset() async {
    final controller = AppControllerScope.of(context);
    if (widget.conversationId == null) {
      const wallpaper = ChatWallpaper.defaultWallpaper();
      setState(() => _draft = wallpaper);
      await controller.setDefaultWallpaper(wallpaper);
      if (mounted) showAppSnackBar(context, 'Фон по умолчанию восстановлен.');
    } else {
      await controller.resetConversationWallpaper(widget.conversationId!);
      if (!mounted) return;
      setState(() => _draft = controller.settings.defaultWallpaper);
      showAppSnackBar(context, 'Для чата восстановлен общий фон.');
    }
  }

  Widget _optionGrid(List<_WallpaperOption> options) {
    final colors = Theme.of(context).colorScheme;
    return SizedBox(
      height: 118,
      child: ListView.separated(
        padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
        scrollDirection: Axis.horizontal,
        itemCount: options.length,
        separatorBuilder: (_, _) => const SizedBox(width: 10),
        itemBuilder: (context, index) {
          final option = options[index];
          final selected = _draft.id == option.wallpaper.id;
          return SizedBox(
            width: 112,
            child: InkWell(
              borderRadius: BorderRadius.circular(kCornerRadius),
              onTap: () => setState(() => _draft = option.wallpaper),
              child: AnimatedContainer(
                duration: Durations.short4,
                curve: Easing.standard,
                decoration: BoxDecoration(
                  borderRadius: BorderRadius.circular(kCornerRadius),
                  border: Border.all(
                    color: selected ? colors.primary : colors.outlineVariant,
                    width: selected ? 3 : 1,
                  ),
                ),
                clipBehavior: Clip.antiAlias,
                child: Column(
                  children: [
                    Expanded(
                      child: WallpaperBackground(
                        wallpaper: option.wallpaper,
                        child: Center(
                          child: selected
                              ? Icon(
                                  Icons.check_circle,
                                  color: colors.primary,
                                  size: 24,
                                )
                              : const SizedBox.shrink(),
                        ),
                      ),
                    ),
                    Container(
                      width: double.infinity,
                      color: colors.surfaceContainerLow,
                      padding: const EdgeInsets.symmetric(
                        horizontal: 5,
                        vertical: 5,
                      ),
                      child: Text(
                        option.title,
                        textAlign: TextAlign.center,
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: Theme.of(context).textTheme.labelSmall,
                      ),
                    ),
                  ],
                ),
              ),
            ),
          );
        },
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final title = widget.conversationId == null ? 'Фон чатов' : 'Фон чата';

    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        children: [
          const SectionHeader('Предпросмотр'),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: ClipRRect(
              borderRadius: BorderRadius.circular(kCornerRadius),
              child: SizedBox(
                height: 250,
                child: WallpaperBackground(
                  wallpaper: _draft,
                  child: Padding(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 12,
                      vertical: 14,
                    ),
                    child: Column(
                      mainAxisAlignment: MainAxisAlignment.end,
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        Align(
                          alignment: Alignment.centerLeft,
                          child: _previewBubble(
                            context,
                            'Привет! Как проходит твой день?',
                            incoming: true,
                          ),
                        ),
                        Align(
                          alignment: Alignment.centerRight,
                          child: _previewBubble(
                            context,
                            'Всё хорошо, спасибо! 😊',
                            incoming: false,
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              ),
            ),
          ),
          const SectionHeader('Однотонные цвета'),
          _optionGrid(_solidOptions),
          const SectionHeader('Узоры'),
          _optionGrid(_patternOptions),
          const SectionHeader('Своя фотография'),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: OutlinedButton.icon(
              onPressed: _savingPhoto ? null : _pickPhoto,
              icon: _savingPhoto
                  ? const SizedBox.square(
                      dimension: 18,
                      child: CircularProgressIndicator(strokeWidth: 2),
                    )
                  : const Icon(Icons.photo_library_outlined),
              label: Text(
                _savingPhoto ? 'Сохраняем локально…' : 'Выбрать фотографию',
              ),
            ),
          ),
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 16),
            child: Text(
              'Фотография остаётся в закрытом хранилище приложения. '
              'Для фона используется масштабирование с заполнением кадра; '
              'фотография не передаётся на рацию.',
              style: theme.textTheme.bodySmall,
            ),
          ),
          SafeArea(
            top: false,
            child: Padding(
              padding: const EdgeInsets.fromLTRB(16, 4, 16, 18),
              child: Wrap(
                spacing: 10,
                runSpacing: 8,
                children: [
                  FilledButton.icon(
                    onPressed: _savingPhoto ? null : _apply,
                    icon: const Icon(Icons.check_rounded),
                    label: const Text('Применить'),
                  ),
                  OutlinedButton(
                    onPressed: _reset,
                    child: const Text('Сбросить'),
                  ),
                  TextButton(
                    onPressed: () => Navigator.of(context).pop(),
                    child: const Text('Отмена'),
                  ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _previewBubble(
    BuildContext context,
    String text, {
    required bool incoming,
  }) {
    final colors = Theme.of(context).colorScheme;
    return Container(
      constraints: const BoxConstraints(maxWidth: 275),
      margin: const EdgeInsets.symmetric(vertical: 4),
      padding: const EdgeInsets.symmetric(horizontal: 13, vertical: 9),
      decoration: BoxDecoration(
        color: incoming
            ? colors.surfaceContainerHighest
            : colors.primaryContainer,
        borderRadius: BorderRadius.circular(kCornerRadius),
      ),
      child: Text(
        text,
        style: TextStyle(
          color: incoming ? colors.onSurface : colors.onPrimaryContainer,
        ),
      ),
    );
  }
}
