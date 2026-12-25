import 'dart:async';
import 'dart:math';
import 'dart:typed_data';

import 'package:flutter/material.dart';
import 'package:qr/qr.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/acoustic_modem.dart';
import '../../../core/phone.dart';
import '../../../shared/widgets/ui_components.dart';

/// What the phone can do without the radio.
enum PhoneTool {
  modem('Звуковой модем', 'Текст звуком на соседний телефон', Icons.graphic_eq),
  siren('Сирена', 'Громкий свист, чтобы вас нашли', Icons.campaign_outlined),
  code('QR-код', 'Wi-Fi рации, точка, код сверки, текст', Icons.qr_code);

  const PhoneTool(this.title, this.subtitle, this.icon);

  final String title;
  final String subtitle;
  final IconData icon;
}

class PhoneToolScreen extends StatelessWidget {
  const PhoneToolScreen({super.key, required this.tool});

  final PhoneTool tool;

  @override
  Widget build(BuildContext context) => Scaffold(
    appBar: AppBar(title: Text(tool.title)),
    body: ListView(
      padding: const EdgeInsets.all(16),
      children: [
        switch (tool) {
          PhoneTool.modem => const _Modem(),
          PhoneTool.siren => const _Siren(),
          PhoneTool.code => const _Code(),
        },
      ],
    ),
  );
}

// --------------------------------------------------------------------- modem

class _Modem extends StatefulWidget {
  const _Modem();

  @override
  State<_Modem> createState() => _ModemState();
}

class _ModemState extends State<_Modem> {
  static const _seconds = 8;

  String _text = '';
  String? _answer;
  bool _listening = false;

  @override
  void dispose() {
    stopSound();
    super.dispose();
  }

  Future<void> _send() async {
    try {
      await playSound(
        AcousticModem.modulate(AcousticModem.frame(_text.trim())),
        rate: AcousticModem.sampleRate,
      );
    } on PhoneRefused catch (error) {
      if (mounted) showAppSnackBar(context, error.reason);
    }
  }

  Future<void> _listen() async {
    setState(() {
      _listening = true;
      _answer = null;
    });
    String answer;
    try {
      final text = AcousticModem.demodulate(
        await recordSound(seconds: _seconds),
      );
      answer = text == null
          ? 'Сообщение не разобрали. Поднесите телефоны ближе и повторите.'
          : 'Принято: $text';
    } on PhoneRefused catch (error) {
      answer = error.reason;
    }
    if (!mounted) return;
    setState(() {
      _listening = false;
      _answer = answer;
    });
  }

  @override
  Widget build(BuildContext context) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    spacing: 12,
    children: [
      const Text(
        'Положите телефоны рядом. На втором нажмите «Слушать», на первом '
        '«Передать звуком». Звук не зашифрован: его может записать любой рядом.',
      ),
      TextField(
        maxLength: 80,
        decoration: const InputDecoration(labelText: 'Текст'),
        onChanged: (value) => setState(() => _text = value),
      ),
      Wrap(
        spacing: 8,
        runSpacing: 8,
        children: [
          FilledButton(
            onPressed: _text.trim().isEmpty || _listening ? null : _send,
            child: const Text('Передать звуком'),
          ),
          FilledButton.tonal(
            onPressed: _listening ? null : _listen,
            child: Text(_listening ? 'Слушаем $_seconds с…' : 'Слушать'),
          ),
        ],
      ),
      if (_listening) const LinearProgressIndicator(),
      if (_answer case final answer?)
        Semantics(
          liveRegion: true,
          child: SelectableText(
            answer,
            style: Theme.of(context).textTheme.titleMedium,
          ),
        ),
    ],
  );
}

// --------------------------------------------------------------------- siren

/// Three sweeps from 2 to 3.5 kHz, where the ear is most sensitive, and a pause.
Uint8List _whistle(int rate) {
  final length = rate * 3 ~/ 2;
  final pcm = ByteData(length * 2);
  var phase = 0.0;
  for (var i = 0; i < length; i++) {
    final t = i / rate;
    if (t >= 1.2) break;
    final sweep = (t % .4) / .4;
    phase += 2 * pi * (2000 + 1500 * sweep) / rate;
    final gain = min(1.0, min(sweep, 1 - sweep) * 40);
    pcm.setInt16(i * 2, (30000 * gain * sin(phase)).round(), Endian.little);
  }
  return pcm.buffer.asUint8List();
}

class _Siren extends StatefulWidget {
  const _Siren();

  @override
  State<_Siren> createState() => _SirenState();
}

class _SirenState extends State<_Siren> with WidgetsBindingObserver {
  bool _on = false;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    // The phone has already silenced it.
    if (state == AppLifecycleState.paused) setState(() => _on = false);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    stopSound();
    super.dispose();
  }

  Future<void> _toggle() async {
    if (_on) {
      setState(() => _on = false);
      return stopSound();
    }
    try {
      await playSound(_whistle(24000), rate: 24000, loop: true);
      if (mounted) setState(() => _on = true);
    } on PhoneRefused catch (error) {
      if (mounted) showAppSnackBar(context, error.reason);
    }
  }

  @override
  Widget build(BuildContext context) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    spacing: 16,
    children: [
      const Text(
        'Прибавьте громкость мультимедиа до конца. Свист идёт, пока открыт '
        'этот экран. Это не сигнал SOS: рация его не передаёт.',
      ),
      FilledButton.icon(
        style: FilledButton.styleFrom(minimumSize: const Size(48, 72)),
        onPressed: _toggle,
        icon: Icon(_on ? Icons.stop : Icons.campaign_outlined),
        label: Text(_on ? 'Остановить' : 'Включить сирену'),
      ),
    ],
  );
}

// ------------------------------------------------------------------- qr code

enum _CodeOf { wifi, place, check, text }

class _Code extends StatefulWidget {
  const _Code();

  @override
  State<_Code> createState() => _CodeState();
}

class _CodeState extends State<_Code> {
  _CodeOf _of = _CodeOf.wifi;
  String _password = '';
  String _text = '';
  bool _locating = false;

  static String _escaped(String value) =>
      value.replaceAllMapped(RegExp(r'[\\;,":]'), (match) => '\\${match[0]}');

  Future<void> _locate() async {
    setState(() => _locating = true);
    final error = await AppControllerScope.of(context).findMe();
    if (!mounted) return;
    setState(() => _locating = false);
    if (error != null) showAppSnackBar(context, error);
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final node = controller.radio.node;
    final here = controller.here;
    final ssid = node?.wifiSsid;
    final (String? data, String hint) = switch (_of) {
      _CodeOf.wifi when ssid == null => (null, 'Нет связи с рацией.'),
      _CodeOf.wifi when _password.length < 8 => (
        null,
        'Введите пароль Wi-Fi рации: приложение его не хранит.',
      ),
      _CodeOf.wifi => (
        'WIFI:S:${_escaped(ssid!)};T:WPA;P:${_escaped(_password)};;',
        'Наведите камеру второго телефона, он подключится к сети $ssid.',
      ),
      _CodeOf.place when here == null => (
        null,
        'Сначала определите свою точку.',
      ),
      _CodeOf.place => (
        'geo:${here!.lat.toStringAsFixed(5)},${here.lon.toStringAsFixed(5)}',
        'Моя точка ${here.coordinates} ±${here.accuracyMeters} м',
      ),
      _CodeOf.check when (node?.sas ?? '').isEmpty => (
        null,
        'Код появится во время обмена ключами, когда рации покажут цифры.',
      ),
      _CodeOf.check => (
        'CL433 SAS ${node!.sas} ${node.name}',
        'Второй телефон прочитает ${node.sas}. Сверьте с цифрами на его рации.',
      ),
      _CodeOf.text when _text.trim().isEmpty => (null, 'Введите текст.'),
      _CodeOf.text => (_text.trim(), 'Прочитает камера любого телефона.'),
    };
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      spacing: 12,
      children: [
        Wrap(
          spacing: 8,
          children: [
            for (final (of, label) in const [
              (_CodeOf.wifi, 'Wi-Fi рации'),
              (_CodeOf.place, 'Моя точка'),
              (_CodeOf.check, 'Код сверки'),
              (_CodeOf.text, 'Текст'),
            ])
              ChoiceChip(
                label: Text(label),
                selected: _of == of,
                onSelected: (_) => setState(() => _of = of),
              ),
          ],
        ),
        if (_of == _CodeOf.wifi)
          TextField(
            key: const ValueKey('password'),
            obscureText: true,
            autocorrect: false,
            enableSuggestions: false,
            maxLength: 32,
            decoration: const InputDecoration(labelText: 'Пароль Wi-Fi рации'),
            onChanged: (value) => setState(() => _password = value),
          ),
        if (_of == _CodeOf.text)
          TextField(
            key: const ValueKey('text'),
            maxLength: 120,
            decoration: const InputDecoration(labelText: 'Текст'),
            onChanged: (value) => setState(() => _text = value),
          ),
        if (_of == _CodeOf.place)
          Align(
            alignment: AlignmentDirectional.centerStart,
            child: FilledButton.tonal(
              onPressed: _locating ? null : _locate,
              child: Text(_locating ? 'Определяем…' : 'Определить точку'),
            ),
          ),
        Text(hint),
        if (data != null)
          Center(
            child: Semantics(
              image: true,
              label: 'Рисунок QR-кода',
              child: SizedBox.square(
                dimension: 240,
                child: CustomPaint(painter: _QrPainter(data)),
              ),
            ),
          ),
      ],
    );
  }
}

/// Black on white in every theme: cameras expect it.
class _QrPainter extends CustomPainter {
  const _QrPainter(this.data);

  final String data;

  @override
  void paint(Canvas canvas, Size size) {
    final code = QrImage(
      QrCode.fromData(data: data, errorCorrectLevel: QrErrorCorrectLevel.M),
    );
    final cell = (size.width / (code.moduleCount + 8)).floorToDouble();
    final edge = (size.width - code.moduleCount * cell) / 2;
    canvas.drawRect(Offset.zero & size, Paint()..color = Colors.white);
    final ink = Paint()..color = Colors.black;
    for (var row = 0; row < code.moduleCount; row++) {
      for (var column = 0; column < code.moduleCount; column++) {
        if (!code.isDark(row, column)) continue;
        canvas.drawRect(
          Rect.fromLTWH(edge + column * cell, edge + row * cell, cell, cell),
          ink,
        );
      }
    }
  }

  @override
  bool shouldRepaint(_QrPainter old) => old.data != data;
}
