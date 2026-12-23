import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';

/// Entry screen: waits for the radio, then creates or asks for its code.
class ConnectionScreen extends StatefulWidget {
  const ConnectionScreen({super.key});

  @override
  State<ConnectionScreen> createState() => _ConnectionScreenState();
}

class _ConnectionScreenState extends State<ConnectionScreen> {
  // The radio's own buttons enter exactly four digits.
  static final RegExp _validCode = RegExp(r'^\d{4}$');

  final TextEditingController _code = TextEditingController();
  final TextEditingController _duress = TextEditingController();
  bool _busy = false;
  bool _obscure = true;
  String? _error;

  @override
  void dispose() {
    _code.dispose();
    _duress.dispose();
    super.dispose();
  }

  Future<void> _submit(Future<String?> Function() command) async {
    if (_busy) return;
    setState(() {
      _busy = true;
      _error = null;
    });
    AppControllerScope.of(context).noteInteraction();
    final error = await command();
    if (!mounted) return;
    _code.clear();
    _duress.clear();
    setState(() {
      _busy = false;
      _error = error;
    });
  }

  void _unlock(RadioBackend radio) {
    if (!_validCode.hasMatch(_code.text)) {
      setState(() => _error = 'PIN-код состоит из 4 цифр.');
      return;
    }
    _submit(() => radio.unlock(_code.text));
  }

  void _provision(RadioBackend radio) {
    if (!_validCode.hasMatch(_code.text) ||
        !_validCode.hasMatch(_duress.text) ||
        _code.text == _duress.text) {
      setState(() => _error = 'Задайте два разных PIN-кода по 4 цифры.');
      return;
    }
    _submit(() => radio.provision(_code.text, _duress.text));
  }

  Widget _codeField(
    TextEditingController controller,
    String label, {
    bool obscure = false,
    String? helper,
    VoidCallback? onSubmitted,
  }) => TextField(
    controller: controller,
    obscureText: obscure && _obscure,
    keyboardType: TextInputType.number,
    maxLength: 4,
    enabled: !_busy,
    onSubmitted: onSubmitted == null ? null : (_) => onSubmitted(),
    decoration: InputDecoration(
      labelText: label,
      helperText: helper,
      helperMaxLines: 4,
      prefixIcon: const Icon(Icons.lock_outline),
      suffixIcon: !obscure
          ? null
          : IconButton(
              tooltip: _obscure ? 'Показать PIN-код' : 'Скрыть PIN-код',
              icon: Icon(
                _obscure
                    ? Icons.visibility_outlined
                    : Icons.visibility_off_outlined,
              ),
              onPressed: () => setState(() => _obscure = !_obscure),
            ),
    ),
  );

  List<Widget> _offline(BuildContext context) => const [
    StatusChip(label: 'Рация не найдена', tone: StatusTone.warning),
    SizedBox(height: 16),
    Text(
      '1. Включите Wi-Fi в меню рации. На экране появятся имя сети '
      '«CyberLink-…» и пароль.\n'
      '2. Подключите телефон к этой сети. Если появится предупреждение об '
      'отсутствии интернета, подтвердите подключение.\n'
      '3. Вернитесь в приложение. Рация определится автоматически.',
    ),
    SizedBox(height: 24),
    LinearProgressIndicator(),
  ];

  List<Widget> _create(RadioBackend radio) => [
    const Text('Ключи шифрования не созданы. Задайте два PIN-кода.'),
    const SizedBox(height: 16),
    _codeField(
      _code,
      'PIN-код',
      helper: 'Разблокирует рацию. После пяти ошибок подряд ключи удаляются.',
    ),
    const SizedBox(height: 12),
    _codeField(
      _duress,
      'PIN-код при принуждении',
      helper: 'Вводится вместо основного и уничтожает ключи шифрования.',
      onSubmitted: () => _provision(radio),
    ),
    const SizedBox(height: 16),
    FilledButton(
      onPressed: _busy ? null : () => _provision(radio),
      child: const Text('Создать ключи'),
    ),
  ];

  List<Widget> _open(RadioBackend radio) => [
    _codeField(
      _code,
      'PIN-код',
      obscure: true,
      helper: 'После пяти ошибок подряд рация удалит ключи.',
      onSubmitted: () => _unlock(radio),
    ),
    const SizedBox(height: 16),
    FilledButton(
      onPressed: _busy ? null : () => _unlock(radio),
      child: const Text('Войти'),
    ),
  ];

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final theme = Theme.of(context);
    final node = radio.node;
    return Scaffold(
      body: SafeArea(
        child: Center(
          child: SingleChildScrollView(
            padding: const EdgeInsets.all(24),
            child: ConstrainedBox(
              constraints: const BoxConstraints(maxWidth: 480),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Text('Cyber-Link', style: theme.textTheme.headlineMedium),
                  const SizedBox(height: 24),
                  if (radio.notice case final notice?) ...[
                    Text(notice),
                    const SizedBox(height: 16),
                  ],
                  ...switch (node?.vault) {
                    _ when !radio.online => _offline(context),
                    VaultState.uninitialized ||
                    VaultState.zeroized => _create(radio),
                    _ => _open(radio),
                  },
                  if (_error != null) ...[
                    const SizedBox(height: 12),
                    Semantics(
                      liveRegion: true,
                      child: Text(
                        _error!,
                        style: TextStyle(color: theme.colorScheme.error),
                      ),
                    ),
                  ],
                  if (radio.isDemo) ...[
                    const SizedBox(height: 24),
                    const DemoBanner(),
                  ],
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}
