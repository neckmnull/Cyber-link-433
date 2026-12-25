import 'dart:async';
import 'dart:math';
import 'dart:typed_data';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/geo.dart';
import '../../../core/phone.dart';
import '../../../shared/widgets/ui_components.dart';
import 'field_screen.dart';

const int _rate = 16000;

Uint8List _beep(double hz) {
  const length = 880;
  final pcm = ByteData(length * 2);
  for (var i = 0; i < length; i++) {
    final gain = min(1.0, min(i / 80, (length - i) / 120));
    pcm.setInt16(
      i * 2,
      (12000 * gain * sin(2 * pi * hz * i / _rate)).round(),
      Endian.little,
    );
  }
  return pcm.buffer.asUint8List();
}

/// "Fox hunting": turn with the radio, note the signal at every azimuth, the
/// strongest one looks at the second radio.
class FoxhuntCard extends StatefulWidget {
  const FoxhuntCard({super.key, required this.active});

  final bool active;

  @override
  State<FoxhuntCard> createState() => _FoxhuntCardState();
}

class _FoxhuntCardState extends State<FoxhuntCard> with WidgetsBindingObserver {
  final List<({int azimuth, int rssi})> _samples = [];
  double _manual = 0;
  bool _sound = false;
  Timer? _next;
  int? _rssi;
  int? _peer;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final radio = AppControllerScope.of(context).radio;
    _rssi = radio.online ? radio.node?.rssi : null;
    if (_peer != radio.node?.peer) {
      _peer = radio.node?.peer;
      _samples.clear();
    }
    if (_rssi == null) _stop();
  }

  @override
  void didUpdateWidget(FoxhuntCard old) {
    super.didUpdateWidget(old);
    if (!widget.active) _stop();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state != AppLifecycleState.resumed && _sound) setState(_stop);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _stop();
    super.dispose();
  }

  void _stop() {
    _sound = false;
    _next?.cancel();
  }

  /// The stronger the signal, the higher and the more often.
  Future<void> _play() async {
    final rssi = _rssi;
    if (!mounted || !_sound || rssi == null) return;
    final strength = ((rssi + 135) / 65).clamp(0.0, 1.0);
    try {
      await playSound(_beep(340 + strength * 760), rate: _rate);
      if (!_sound) return;
      _next = Timer(
        Duration(milliseconds: (750 - strength * 610).round()),
        _play,
      );
    } on PhoneRefused catch (error) {
      if (!mounted) return;
      setState(_stop);
      showAppSnackBar(context, error.reason);
    }
  }

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final node = controller.radio.node;
    final rssi = _rssi;
    final best = _samples.isEmpty
        ? null
        : _samples.reduce((a, b) => a.rssi >= b.rssi ? a : b);
    return FieldPanel(
      title: 'Поиск рации по сигналу',
      children: [
        const Text(
          'Поворачивайтесь с рацией и засекайте сигнал. Уровень меняется '
          'только с новым пакетом: попросите собеседника писать.',
        ),
        Text(
          rssi == null
              ? 'Рация ещё не приняла ни одного пакета'
              : [
                  'Сигнал $rssi дБм',
                  if (node?.snr case final snr?) 'SNR $snr дБ',
                  if (node?.lastRxSeconds case final age?) '$age с назад',
                ].join(' · '),
          style: Theme.of(context).textTheme.titleMedium,
        ),
        ValueListenableBuilder<double?>(
          valueListenable: controller.compass,
          builder: (context, heading, _) {
            final azimuth = (heading ?? _manual).round() % 360;
            return Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              spacing: 8,
              children: [
                Text(
                  'Азимут $azimuth° (${compassPoint(azimuth.toDouble())}), '
                  '${heading == null ? 'задан рукой' : 'по компасу'}',
                ),
                if (heading == null)
                  Slider(
                    max: 359,
                    value: _manual,
                    label: '$azimuth°',
                    onChanged: (value) => setState(() => _manual = value),
                  ),
                Wrap(
                  spacing: 8,
                  runSpacing: 8,
                  children: [
                    FilledButton(
                      onPressed: rssi == null
                          ? null
                          : () => setState(() {
                              if (_samples.length == 64) _samples.removeAt(0);
                              _samples.add((azimuth: azimuth, rssi: rssi));
                            }),
                      child: const Text('Засечь сигнал'),
                    ),
                    OutlinedButton(
                      onPressed: _samples.isEmpty
                          ? null
                          : () => setState(_samples.clear),
                      child: const Text('Сброс'),
                    ),
                  ],
                ),
              ],
            );
          },
        ),
        if (best != null) ...[
          Text(
            'Сильнее всего: ${best.azimuth}° '
            '(${compassPoint(best.azimuth.toDouble())}), ${best.rssi} дБм',
            style: Theme.of(context).textTheme.titleMedium,
          ),
          Text(
            'Замеры: ${_samples.map((s) => '${s.azimuth}° ${s.rssi}').join(' · ')}',
          ),
        ],
        SwitchListTile(
          contentPadding: EdgeInsets.zero,
          title: const Text('Искать на слух'),
          subtitle: const Text('Чем сильнее сигнал, тем выше и чаще писк'),
          value: _sound,
          onChanged: rssi == null
              ? null
              : (on) {
                  setState(() => on ? _sound = true : _stop());
                  if (on) _play();
                },
        ),
      ],
    );
  }
}
