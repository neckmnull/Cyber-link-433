import 'package:flutter/material.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/acoustic_modem.dart' show radioTextBytes;
import '../../../core/backend/radio_math.dart';
import '../../../core/backend/wire_codec.dart';
import '../../../shared/models/message.dart';
import '../../../shared/widgets/status_tone.dart';
import '../../../shared/widgets/ui_components.dart';
import '../../groups/presentation/group_style.dart';

/// How one message travels.
class MessageDetailsScreen extends StatelessWidget {
  const MessageDetailsScreen({super.key, required this.id});

  final String id;

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    final node = controller.radio.node;
    final m = controller.radio.allMessages.where((m) => m.id == id).firstOrNull;
    if (m == null) {
      return Scaffold(
        appBar: AppBar(title: const Text('Сведения о передаче')),
        body: const EmptyState(
          icon: Icons.info_outline,
          title: 'Сообщения нет',
          message: 'Оно удалено из приложения.',
        ),
      );
    }
    final bytes = radioTextBytes(m.wire);
    final sf = node?.spreadingFactor ?? 7;
    final chat = m.group
        ? 'группа ${node?.group?.name ?? ''}'.trim()
        : controller.peerName;
    return Scaffold(
      appBar: AppBar(title: const Text('Сведения о передаче')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          Align(
            alignment: AlignmentDirectional.centerStart,
            child: StatusChip(
              label: m.group && !m.incoming
                  ? groupStatusDisplay(m).semantics
                  : m.status.label,
              tone: statusTone(m.status),
            ),
          ),
          const SizedBox(height: 12),
          Text(m.error ?? m.status.explanation),
          const SizedBox(height: 16),
          for (final (label, value) in [
            ('Сообщение', m.preview),
            (m.incoming ? 'Откуда' : 'Куда', m.who ?? chat),
            (m.incoming ? 'Получено' : 'Создано', messageTime(m)),
            if (m.status != MessageStatus.queued && m.error == null)
              ('Номер в рации', '${m.nodeId}'),
            ('Шифрование', m.open ? 'нет, открытый текст' : 'есть'),
            if (m.quote case final quote?) ('Ответ на', quote),
            if (m.ttlSeconds > 0) ('Исчезнет через', '${m.ttlSeconds} с'),
            ('Размер текста', '${utf8Length(m.wire)} байт'),
            ('Рация передаст', 'не больше $bytes байт'),
            (
              'Время в эфире',
              'до ${airtimeMs(bytes + kPacketOverhead, sf).round()} мс (SF$sf)',
            ),
          ])
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 6),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(label, style: Theme.of(context).textTheme.labelMedium),
                  SelectableText(value),
                ],
              ),
            ),
        ],
      ),
    );
  }
}
