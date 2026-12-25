import 'dart:math';

import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../app/theme/app_theme.dart';
import '../../../core/backend/field_codec.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/message.dart';
import '../../../shared/widgets/ui_components.dart';

bool _send(
  BuildContext context,
  String wire, {
  bool urgent = false,
  bool group = false,
}) {
  final sent = AppControllerScope.of(context).radio
      .sendField(wire, urgent: urgent, group: group);
  if (!sent) {
    showAppSnackBar(
      context,
      'Не отправлено: не помещается в один радиопакет. Сократите текст.',
    );
  }
  return sent;
}

Future<void> composeCheckIn(BuildContext context, {bool group = false}) async {
  final radio = AppControllerScope.of(context).radio;
  final wire = await showDialog<String>(
    context: context,
    builder: (_) => _CheckInDialog(radio.node?.batteryPercent, radio.textLimit),
  );
  if (wire != null && context.mounted) _send(context, wire, group: group);
}

Future<void> composeMedevac(BuildContext context, {bool group = false}) async {
  final controller = AppControllerScope.of(context);
  final result = await showDialog<(String, bool)>(
    context: context,
    builder: (_) => _MedevacDialog(controller.radio.textLimit),
  );
  if (result == null || !context.mounted) return;
  if (!_send(context, result.$1, urgent: true, group: group) || !result.$2) {
    return;
  }
  final error = await controller.sendLocation(group: group);
  if (error != null && context.mounted) {
    showAppSnackBar(
      context,
      'Медкарта добавлена в очередь без координат: $error',
    );
  }
}

Future<void> composePoll(BuildContext context, {bool group = false}) async {
  final limit = AppControllerScope.of(context).radio.textLimit;
  final wire = await showDialog<String>(
    context: context,
    builder: (_) => _PollDialog(limit),
  );
  if (wire != null && context.mounted) _send(context, wire, group: group);
}

Future<void> composeSketch(BuildContext context, {bool group = false}) async {
  final wire = await Navigator.of(context)
      .push<String>(MaterialPageRoute(builder: (_) => const SketchPadScreen()));
  if (wire != null && context.mounted) _send(context, wire, group: group);
}

// ------------------------------------------------------------------ dialogs

/// The dialog returns [result]; null: it cannot be sent yet.
List<Widget> _sendActions(BuildContext context, Object? result) => [
  TextButton(
    onPressed: () => Navigator.of(context).pop(),
    child: const Text('Отмена'),
  ),
  FilledButton(
    onPressed: result == null ? null : () => Navigator.of(context).pop(result),
    child: const Text('Отправить'),
  ),
];

class _CheckInDialog extends StatefulWidget {
  const _CheckInDialog(this.battery, this.limit);

  /// The radio's own reading; null when it runs from a cable.
  final int? battery;

  /// Bytes in one radio packet.
  final int limit;

  @override
  State<_CheckInDialog> createState() => _CheckInDialogState();
}

class _CheckInDialogState extends State<_CheckInDialog> {
  String _status = 'ok';
  int _people = 1;
  final _note = TextEditingController();

  @override
  void dispose() {
    _note.dispose();
    super.dispose();
  }

  String get _wire => widget.battery == null
      ? '${kCheckInLabels[_status]}. Человек: $_people. ${_note.text}'.trim()
      : encodeCheckIn(_status, widget.battery!, _people, _note.text);

  @override
  Widget build(BuildContext context) {
    final battery = widget.battery;
    final wire = _wire;
    final bytes = utf8Length(wire);
    final tooLong = bytes > widget.limit;
    return AlertDialog(
      title: const Text('Отметка о состоянии'),
      content: SingleChildScrollView(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                for (final MapEntry(:key, :value) in kCheckInLabels.entries)
                  ChoiceChip(
                    label: Text(value),
                    selected: _status == key,
                    onSelected: (_) => setState(() => _status = key),
                  ),
              ],
            ),
            const SizedBox(height: 16),
            Row(
              children: [
                const Expanded(child: Text('Человек в группе')),
                IconButton(
                  tooltip: 'Меньше',
                  onPressed: _people > 1
                      ? () => setState(() => _people--)
                      : null,
                  icon: const Icon(Icons.remove),
                ),
                Text('$_people'),
                IconButton(
                  tooltip: 'Больше',
                  onPressed: _people < 20
                      ? () => setState(() => _people++)
                      : null,
                  icon: const Icon(Icons.add),
                ),
              ],
            ),
            Text(
              battery == null
                  ? 'Без показания батареи отправим обычный текст.'
                  : 'Заряд рации $battery % возьмётся из её показаний.',
            ),
            const SizedBox(height: 8),
            TextField(
              controller: _note,
              maxLength: 48,
              onChanged: (_) => setState(() {}),
              decoration: const InputDecoration(labelText: 'Заметка'),
            ),
            if (tooLong)
              Text(
                'Слишком длинно для одного радиопакета: '
                '$bytes байт из ${widget.limit}. Сократите заметку.',
                style: TextStyle(color: Theme.of(context).colorScheme.error),
              ),
          ],
        ),
      ),
      actions: _sendActions(context, tooLong ? null : wire),
    );
  }
}

const List<String> _injuryPresets = <String>[
  'Травма ноги',
  'Переохлаждение',
  'Ожог',
  'Обезвоживание',
  'Кровотечение',
];

class _MedevacDialog extends StatefulWidget {
  const _MedevacDialog(this.limit);

  /// Bytes in one radio packet.
  final int limit;

  @override
  State<_MedevacDialog> createState() => _MedevacDialogState();
}

class _MedevacDialogState extends State<_MedevacDialog> {
  String _urgency = 'red';
  bool _conscious = true;
  bool _withPosition = true;
  final _injury = TextEditingController();
  final _note = TextEditingController();

  @override
  void dispose() {
    _injury.dispose();
    _note.dispose();
    super.dispose();
  }

  String get _wire => encodeMedevac(
    _urgency,
    conscious: _conscious,
    injury: _injury.text,
    note: _note.text,
  );

  @override
  Widget build(BuildContext context) {
    final wire = _wire;
    final bytes = utf8Length(wire);
    final tooLong = bytes > widget.limit;
    return AlertDialog(
      title: const Text('Медкарта'),
      content: SingleChildScrollView(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Wrap(
              spacing: 8,
              children: [
                for (final MapEntry(:key, :value) in kUrgencyLabels.entries)
                  ChoiceChip(
                    label: Text(value),
                    selected: _urgency == key,
                    onSelected: (_) => setState(() => _urgency = key),
                  ),
              ],
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _injury,
              maxLength: 24,
              onChanged: (_) => setState(() {}),
              decoration: const InputDecoration(labelText: 'Что случилось'),
            ),
            Wrap(
              spacing: 8,
              children: [
                for (final preset in _injuryPresets)
                  ActionChip(
                    label: Text(preset),
                    onPressed: () => setState(() => _injury.text = preset),
                  ),
              ],
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('В сознании'),
              value: _conscious,
              onChanged: (v) => setState(() => _conscious = v),
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Приложить координаты'),
              subtitle: const Text('Отдельным сообщением после медкарты'),
              value: _withPosition,
              onChanged: (v) => setState(() => _withPosition = v),
            ),
            TextField(
              controller: _note,
              maxLength: 48,
              onChanged: (_) => setState(() {}),
              decoration: const InputDecoration(labelText: 'Заметка'),
            ),
            if (tooLong)
              Text(
                'Слишком длинно для одного радиопакета: '
                '$bytes байт из ${widget.limit}. Сократите текст.',
                style: TextStyle(color: Theme.of(context).colorScheme.error),
              ),
          ],
        ),
      ),
      actions: _sendActions(context, tooLong ? null : (wire, _withPosition)),
    );
  }
}

class _PollDialog extends StatefulWidget {
  const _PollDialog(this.limit);

  /// Bytes in one radio packet.
  final int limit;

  @override
  State<_PollDialog> createState() => _PollDialogState();
}

class _PollDialogState extends State<_PollDialog> {
  final _question = TextEditingController();
  final _options = List.generate(4, (_) => TextEditingController());

  @override
  void dispose() {
    _question.dispose();
    for (final o in _options) {
      o.dispose();
    }
    super.dispose();
  }

  String? get _wire =>
      encodePoll(_question.text, [for (final o in _options) o.text]);

  @override
  Widget build(BuildContext context) => AlertDialog(
    title: const Text('Опрос'),
    content: SingleChildScrollView(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          TextField(
            controller: _question,
            maxLength: 48,
            onChanged: (_) => setState(() {}),
            decoration: const InputDecoration(labelText: 'Вопрос'),
          ),
          for (final (index, option) in _options.indexed)
            TextField(
              controller: option,
              maxLength: 22,
              onChanged: (_) => setState(() {}),
              decoration: InputDecoration(
                labelText: 'Вариант ${index + 1}',
                helperText: index < 2 ? null : 'Необязательно',
              ),
            ),
          Text(
            (_wire == null ? 0 : utf8Length(_wire!)) > widget.limit
                ? 'Слишком длинно для одного радиопакета: '
                      '${utf8Length(_wire!)} байт из ${widget.limit}. Сократите '
                      'вопрос или варианты.'
                : 'Ответ собеседника засчитывается, только когда он пришёл по '
                      'радио.',
          ),
        ],
      ),
    ),
    actions: _sendActions(
      context,
      _wire == null || utf8Length(_wire!) > widget.limit ? null : _wire,
    ),
  );
}

// ------------------------------------------------------------------- sketch

class SketchPadScreen extends StatefulWidget {
  const SketchPadScreen({super.key});

  @override
  State<SketchPadScreen> createState() => _SketchPadScreenState();
}

class _SketchPadScreenState extends State<SketchPadScreen> {
  final List<List<Point<int>>> _strokes = <List<Point<int>>>[];

  Point<int> _toCanvas(Offset local, double side) => Point(
    (local.dx / side * 256).round().clamp(0, 255),
    (local.dy / side * 256).round().clamp(0, 255),
  );

  @override
  Widget build(BuildContext context) {
    final wire = encodeSketch(_strokes);
    final sent = wire == null ? null : decodeSketch(wire);
    return Scaffold(
      appBar: AppBar(
        title: const Text('Рисунок'),
        actions: [
          IconButton(
            tooltip: 'Отменить штрих',
            onPressed: _strokes.isEmpty
                ? null
                : () => setState(_strokes.removeLast),
            icon: const Icon(Icons.undo),
          ),
          IconButton(
            tooltip: 'Очистить',
            onPressed: _strokes.isEmpty ? null : () => setState(_strokes.clear),
            icon: const Icon(Icons.delete_outline),
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          const Text(
            'Рисунок упрощается, чтобы уместиться в одно радиосообщение '
            '(120 байт). Ниже рамки показано, что получит собеседник.',
          ),
          const SizedBox(height: 12),
          LayoutBuilder(
            builder: (context, constraints) {
              final side = constraints.maxWidth;
              return GestureDetector(
                onPanStart: (d) => setState(
                  () => _strokes.add([_toCanvas(d.localPosition, side)]),
                ),
                onPanUpdate: (d) => setState(
                  () => _strokes.last.add(_toCanvas(d.localPosition, side)),
                ),
                child: SketchView(Sketch(_strokes), size: side, border: true),
              );
            },
          ),
          const SizedBox(height: 16),
          Text(
            wire == null
                ? 'Нарисуйте что-нибудь'
                : 'Будет отправлено: ${wire.length} байт из 120',
            style: Theme.of(context).textTheme.titleSmall,
          ),
          if (sent != null) ...[
            const SizedBox(height: 8),
            SketchView(sent, size: 160, border: true),
          ],
          const SizedBox(height: 16),
          FilledButton(
            onPressed: wire == null
                ? null
                : () => Navigator.of(context).pop(wire),
            child: const Text('Отправить рисунок'),
          ),
        ],
      ),
    );
  }
}

class SketchView extends StatelessWidget {
  const SketchView(
    this.sketch, {
    super.key,
    this.size = 180,
    this.border = false,
    this.color,
  });

  final Sketch sketch;
  final double size;
  final bool border;
  final Color? color;

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    return Container(
      width: size,
      height: size,
      decoration: border
          ? BoxDecoration(
              color: colors.surfaceContainerLow,
              border: Border.all(color: colors.outlineVariant),
              borderRadius: BorderRadius.circular(kCornerRadius),
            )
          : null,
      child: CustomPaint(
        painter: _SketchPainter(sketch, color ?? colors.onSurface),
      ),
    );
  }
}

class _SketchPainter extends CustomPainter {
  _SketchPainter(this.sketch, this.color);

  final Sketch sketch;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    final scale = size.width / 256;
    final paint = Paint()
      ..color = color
      ..strokeWidth = 3
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round
      ..style = PaintingStyle.stroke;
    for (final stroke in sketch.strokes) {
      if (stroke.isEmpty) continue;
      final path = Path()
        ..moveTo(stroke.first.x * scale, stroke.first.y * scale);
      for (final p in stroke.skip(1)) {
        path.lineTo(p.x * scale, p.y * scale);
      }
      if (stroke.length == 1) path.relativeLineTo(0.1, 0);
      canvas.drawPath(path, paint);
    }
  }

  @override
  bool shouldRepaint(_SketchPainter old) => true;
}

// ----------------------------------------------------------------- rendering

/// Who voted for what. Only votes that reached the other side count: a vote
/// from the air, or my own vote once the radio confirmed delivery.
typedef PollVotes = ({
  String? mine,
  MessageStatus? mineStatus,
  String? theirs,
  Map<String, String> byVoter,
});

PollVotes votesFor(ChatMessage poll, List<ChatMessage> messages) {
  final payload = poll.field;
  if (payload is! Poll) {
    return (
      mine: null,
      mineStatus: null,
      theirs: null,
      byVoter: const <String, String>{},
    );
  }
  final quote = String.fromCharCodes(poll.preview.runes.take(28));
  String? mine;
  MessageStatus? mineStatus;
  String? theirs;
  final byVoter = <String, String>{};
  for (final m in messages) {
    if (m.group != poll.group) continue;
    final vote = m.vote;
    if (vote == null || m.quote?.trim() != quote.trim()) continue;
    if (!payload.options.contains(vote)) continue;
    if (m.incoming) {
      theirs = vote;
      final voter = poll.group ? (m.who ?? 'участник') : 'собеседник';
      byVoter[voter] = vote;
    } else {
      mine = vote;
      mineStatus = m.status;
    }
  }
  return (
    mine: mine,
    mineStatus: mineStatus,
    theirs: theirs,
    byVoter: Map<String, String>.unmodifiable(byVoter),
  );
}

class FieldCard extends StatelessWidget {
  const FieldCard({
    super.key,
    required this.payload,
    required this.textColor,
    this.votes,
    this.onVote,
  });

  final FieldPayload payload;
  final Color textColor;
  final PollVotes? votes;
  final ValueChanged<String>? onVote;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final title = theme.textTheme.titleSmall?.copyWith(color: textColor);
    final body = theme.textTheme.bodyMedium?.copyWith(color: textColor);
    Widget line(IconData icon, String text, {Color? color}) => Padding(
      padding: const EdgeInsets.only(bottom: 4),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Icon(icon, size: 18, color: color ?? textColor),
          const SizedBox(width: 8),
          Flexible(
            child: Text(text, style: title?.copyWith(color: color)),
          ),
        ],
      ),
    );
    final alarm = theme.colorScheme.error;

    return switch (payload) {
      CheckIn(
        :final status,
        :final statusLabel,
        :final battery,
        :final people,
        :final note,
      ) =>
        Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            line(
              status == 'help'
                  ? Icons.warning_amber
                  : Icons.where_to_vote_outlined,
              'Отметка: $statusLabel',
              color: status == 'help' ? alarm : null,
            ),
            Text('Человек: $people · заряд рации $battery %', style: body),
            if (note.isNotEmpty) Text(note, style: body),
          ],
        ),
      Medevac(
        :final urgency,
        :final urgencyLabel,
        :final conscious,
        :final injury,
        :final note,
      ) =>
        Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            line(
              Icons.medical_services_outlined,
              'Медкарта: $urgencyLabel',
              color: urgency == 'red' ? alarm : null,
            ),
            Text(injury, style: body),
            Text(conscious ? 'В сознании' : 'Без сознания', style: body),
            if (note.isNotEmpty) Text(note, style: body),
          ],
        ),
      Weather(
        :final pressureHpa,
        :final altitudeM,
        :final lux,
        :final magneticUt,
        :final note,
      ) =>
        Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            line(Icons.cloud_outlined, 'Метеосводка'),
            Text(
              'Давление $pressureHpa гПа · высота $altitudeM м\n'
              'Освещённость $lux лк · магнитное поле $magneticUt мкТл',
              style: body,
            ),
            if (note.isNotEmpty) Text(note, style: body),
          ],
        ),
      Poll(:final question, :final options) => Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          line(Icons.poll_outlined, question),
          for (final option in options)
            Padding(
              padding: const EdgeInsets.only(top: 4),
              child: OutlinedButton(
                style: OutlinedButton.styleFrom(
                  foregroundColor: textColor,
                  minimumSize: const Size(0, 48),
                ),
                onPressed: onVote == null ? null : () => onVote!(option),
                child: Text(
                  [
                    option,
                    if (votes?.mine == option) 'вы',
                    for (final entry
                        in votes?.byVoter.entries ??
                            const <MapEntry<String, String>>[])
                      if (entry.value == option) entry.key,
                  ].join(' · '),
                ),
              ),
            ),
          if (votes?.mine != null &&
              votes!.mineStatus != MessageStatus.delivered)
            Text(
              'Ваш голос ещё не доставлен: ${votes!.mineStatus!.label.toLowerCase()}',
              style: body,
            ),
        ],
      ),
      Sketch() => SketchView(
        payload as Sketch,
        color: textColor,
        size: min(220, MediaQuery.sizeOf(context).width * 0.6),
      ),
      DeadDrop(:final slot, :final body) => Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          line(Icons.inventory_2_outlined, 'Тайник $slot'),
          Text(
            body,
            style: theme.textTheme.bodyMedium?.copyWith(color: textColor),
          ),
        ],
      ),
      RouteNote() || RoutePart() => line(Icons.map_outlined, payload.preview),
      FileNote(:final name, :final chunks, :final previewText) => Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          line(Icons.description_outlined, 'Файл «$name», частей: $chunks'),
          if (previewText.isNotEmpty) Text(previewText, style: body),
          Text('Приём файлов целиком не поддерживается.', style: body),
        ],
      ),
    };
  }
}
