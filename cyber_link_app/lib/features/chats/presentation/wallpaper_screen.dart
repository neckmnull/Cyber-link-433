import 'package:flutter/material.dart';
import 'package:image_picker/image_picker.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/storage/app_settings.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../../shared/widgets/wallpaper_background.dart';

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
    'Лаванда',
    ChatWallpaper(
      id: 'solid-lavender',
      kind: WallpaperKind.solid,
      colors: [0xFFD9CCE8],
    ),
  ),
  _WallpaperOption(
    'Серо-голубой',
    ChatWallpaper(
      id: 'solid-blue',
      kind: WallpaperKind.solid,
      colors: [0xFFB9D2E0],
    ),
  ),
  _WallpaperOption(
    'Кремовый',
    ChatWallpaper(
      id: 'solid-cream',
      kind: WallpaperKind.solid,
      colors: [0xFFEADBC1],
    ),
  ),
  _WallpaperOption(
    'Розовый',
    ChatWallpaper(
      id: 'solid-pink',
      kind: WallpaperKind.solid,
      colors: [0xFFE6C5CE],
    ),
  ),
  _WallpaperOption(
    'Мята',
    ChatWallpaper(
      id: 'solid-mint',
      kind: WallpaperKind.solid,
      colors: [0xFFBBD9CB],
    ),
  ),
  _WallpaperOption(
    'Тёмный фиолет',
    ChatWallpaper(
      id: 'solid-violet',
      kind: WallpaperKind.solid,
      colors: [0xFF453452],
    ),
  ),
  _WallpaperOption(
    'Ночной синий',
    ChatWallpaper(
      id: 'solid-navy',
      kind: WallpaperKind.solid,
      colors: [0xFF203248],
    ),
  ),
  _WallpaperOption(
    'Графит',
    ChatWallpaper(
      id: 'solid-charcoal',
      kind: WallpaperKind.solid,
      colors: [0xFF303236],
    ),
  ),
];

const _gradientOptions = <_WallpaperOption>[
  _WallpaperOption(
    'Лавандовый закат',
    ChatWallpaper(
      id: 'gradient-lavender',
      kind: WallpaperKind.gradient,
      colors: [0xFFBCACD8, 0xFFE4BFCF],
    ),
  ),
  _WallpaperOption(
    'Морской бриз',
    ChatWallpaper(
      id: 'gradient-blue',
      kind: WallpaperKind.gradient,
      colors: [0xFF8DAFCB, 0xFFB2A5D2],
    ),
  ),
  _WallpaperOption(
    'Персик',
    ChatWallpaper(
      id: 'gradient-peach',
      kind: WallpaperKind.gradient,
      colors: [0xFFECC7A0, 0xFFD68F85],
    ),
  ),
  _WallpaperOption(
    'Лесная дымка',
    ChatWallpaper(
      id: 'gradient-mint',
      kind: WallpaperKind.gradient,
      colors: [0xFFABD5C2, 0xFF6CA7A5],
    ),
  ),
  _WallpaperOption(
    'Сумерки',
    ChatWallpaper(
      id: 'gradient-night',
      kind: WallpaperKind.gradient,
      colors: [0xFF403056, 0xFF171C2C],
    ),
  ),
  _WallpaperOption(
    'Тёплый закат',
    ChatWallpaper(
      id: 'gradient-sunset',
      kind: WallpaperKind.gradient,
      colors: [0xFFD79D72, 0xFFA35479],
    ),
  ),
];

const _expressiveOptions = <_WallpaperOption>[
  _WallpaperOption(
    'Радиосвязь',
    ChatWallpaper(
      id: 'expressive-radio',
      kind: WallpaperKind.expressive,
      colors: [0xFFCEE0D9, 0xFF779D90],
    ),
  ),
  _WallpaperOption(
    'Созвездие',
    ChatWallpaper(
      id: 'expressive-stars',
      kind: WallpaperKind.expressive,
      colors: [0xFFDED4EB, 0xFF9C87B7],
    ),
  ),
  _WallpaperOption(
    'Экспедиция',
    ChatWallpaper(
      id: 'expressive-hike',
      kind: WallpaperKind.expressive,
      colors: [0xFF253743, 0xFF607D8F],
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
  bool _initialized = false;
  bool _saving = false;
  bool _savingPhoto = false;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    if (_initialized) return;
    final settings = AppControllerScope.of(context).settings;
    _initialized = true;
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
    final id = widget.conversationId;
    setState(() => _saving = true);
    final saved = id == null
        ? await controller.setDefaultWallpaper(_draft)
        : await controller.setConversationWallpaper(id, _draft);
    if (!mounted) return;
    setState(() => _saving = false);
    if (!saved) {
      showAppSnackBar(context, 'Не удалось сохранить фон.');
      return;
    }
    showAppSnackBar(context, 'Фон чата изменён.');
    Navigator.of(context).pop();
  }

  Future<void> _reset() async {
    final controller = AppControllerScope.of(context);
    final id = widget.conversationId;
    setState(() => _saving = true);
    final saved = id == null
        ? await controller.setDefaultWallpaper(
            const ChatWallpaper.defaultWallpaper(),
          )
        : await controller.resetConversationWallpaper(id);
    if (!mounted) return;
    setState(() {
      _saving = false;
      if (saved) _draft = controller.settings.wallpaperFor(id ?? '');
    });
    showAppSnackBar(
      context,
      saved ? 'Фон по умолчанию восстановлен.' : 'Не удалось сбросить фон.',
    );
  }

  Widget _optionGrid(List<_WallpaperOption> options) {
    final colors = Theme.of(context).colorScheme;
    final busy = _saving || _savingPhoto;
    return SizedBox(
      height: 122,
      child: ListView.separated(
        padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
        scrollDirection: Axis.horizontal,
        itemCount: options.length,
        separatorBuilder: (_, _) => const SizedBox(width: 10),
        itemBuilder: (context, index) {
          final option = options[index];
          final selected = _draft.id == option.wallpaper.id;
          return SizedBox(
            width: 128,
            child: InkWell(
              borderRadius: BorderRadius.circular(18),
              onTap: busy
                  ? null
                  : () => setState(() => _draft = option.wallpaper),
              child: AnimatedContainer(
                duration: MediaQuery.disableAnimationsOf(context)
                    ? Durations.short2
                    : Durations.short4,
                curve: Easing.standard,
                decoration: BoxDecoration(
                  borderRadius: BorderRadius.circular(18),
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
                              ? DecoratedBox(
                                  decoration: BoxDecoration(
                                    color: colors.primaryContainer,
                                    shape: BoxShape.circle,
                                  ),
                                  child: Padding(
                                    padding: const EdgeInsets.all(4),
                                    child: Icon(
                                      Icons.check_rounded,
                                      color: colors.onPrimaryContainer,
                                      size: 18,
                                    ),
                                  ),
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
    final busy = _saving || _savingPhoto;
    final title = widget.conversationId == null ? 'Фон чатов' : 'Фон чата';

    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 16),
        children: [
          const SectionHeader('Предпросмотр'),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: ClipRRect(
              borderRadius: BorderRadius.circular(22),
              child: WallpaperBackground(
                wallpaper: _draft,
                child: ConstrainedBox(
                  constraints: const BoxConstraints(minHeight: 220),
                  child: Padding(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 12,
                      vertical: 14,
                    ),
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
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
                            'Всё хорошо, связь чистая!',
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
          const SectionHeader('Градиенты'),
          _optionGrid(_gradientOptions),
          const SectionHeader('Значки фона'),
          _optionGrid(_expressiveOptions),
          const SectionHeader('Своя фотография'),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: OutlinedButton.icon(
              onPressed: busy ? null : _pickPhoto,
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
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
            child: Text(
              'Фотография остаётся в закрытом хранилище приложения. '
              'Для фона используется масштабирование с заполнением кадра; '
              'фотография не передаётся на рацию.',
              style: theme.textTheme.bodySmall,
            ),
          ),
        ],
      ),
      bottomNavigationBar: Material(
        color: theme.colorScheme.surface,
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            const Divider(height: 1),
            SafeArea(
              top: false,
              child: Padding(
                padding: const EdgeInsets.fromLTRB(16, 10, 16, 16),
                child: Wrap(
                  spacing: 10,
                  runSpacing: 8,
                  children: [
                    FilledButton.icon(
                      onPressed: busy ? null : _apply,
                      icon: const Icon(Icons.check_rounded),
                      label: const Text('Применить'),
                    ),
                    OutlinedButton(
                      onPressed: busy ? null : _reset,
                      child: const Text('Сбросить'),
                    ),
                    TextButton(
                      onPressed: busy
                          ? null
                          : () => Navigator.of(context).pop(),
                      child: const Text('Отмена'),
                    ),
                  ],
                ),
              ),
            ),
          ],
        ),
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
        borderRadius: BorderRadius.circular(18),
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
