import 'package:flutter/material.dart';

import '../../../../app/theme/app_theme.dart';
import '../../../../core/backend/field_codec.dart';
import '../../../../shared/models/message.dart';
import '../../../field/presentation/field_tools.dart';
import '../../../field/presentation/route_message.dart';
import '../../../groups/presentation/group_style.dart';
import '../../../../shared/widgets/ui_components.dart';

IconData _statusIcon(MessageStatus status) => switch (status) {
  MessageStatus.queued => Icons.schedule,
  MessageStatus.transmitting => Icons.cell_tower,
  MessageStatus.partial => Icons.timelapse,
  MessageStatus.delivered => Icons.check,
  MessageStatus.received => Icons.call_received,
  MessageStatus.unknown => Icons.help_outline,
  MessageStatus.failed => Icons.error_outline,
};

class MessageBubble extends StatelessWidget {
  const MessageBubble({
    super.key,
    required this.message,
    this.starred = false,
    this.onLongPress,
    this.votes,
    this.onVote,
  });

  final ChatMessage message;
  final bool starred;
  final VoidCallback? onLongPress;
  final PollVotes? votes;
  final ValueChanged<String>? onVote;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    final mine = !message.incoming;
    final bubbleColor = mine
        ? colors.primaryContainer
        : colors.surfaceContainerHighest;
    final textColor = mine ? colors.onPrimaryContainer : colors.onSurface;
    final time = messageTime(message);
    final groupStatus = message.group && mine
        ? groupStatusDisplay(message)
        : null;
    final statusSemantics = groupStatus?.semantics ?? message.status.label;
    final statusIcon = groupStatus != null
        ? groupStatus.icon
        : _statusIcon(message.status);
    final statusLabel = groupStatus?.label ?? message.status.label;

    return Semantics(
      label:
          '${mine ? 'Исходящее' : 'Входящее'} сообщение'
          '${!mine && message.who != null ? ' от ${message.who}' : ''}: '
          '${message.preview}. '
          '${starred ? 'В избранном. ' : ''}'
          '${mine ? '$statusSemantics. ' : ''}$time.',
      child: Align(
        alignment: mine ? Alignment.centerRight : Alignment.centerLeft,
        child: ConstrainedBox(
          constraints: BoxConstraints(
            maxWidth: MediaQuery.sizeOf(context).width * 0.82,
          ),
          child: Padding(
            padding: const EdgeInsets.symmetric(vertical: 4, horizontal: 16),
            child: Material(
              color: bubbleColor,
              clipBehavior: Clip.antiAlias,
              borderRadius: BorderRadius.only(
                topLeft: const Radius.circular(M3Shape.medium),
                topRight: const Radius.circular(M3Shape.medium),
                bottomLeft: Radius.circular(
                  mine ? M3Shape.medium : M3Shape.extraSmall,
                ),
                bottomRight: Radius.circular(
                  mine ? M3Shape.extraSmall : M3Shape.medium,
                ),
              ),
              child: InkWell(
                onLongPress: onLongPress,
                child: Padding(
                  padding: const EdgeInsets.symmetric(
                    horizontal: 14,
                    vertical: 10,
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      if (message.group && !mine && message.who != null)
                        Padding(
                          padding: const EdgeInsets.only(bottom: 4),
                          child: Text(
                            message.who!,
                            style: theme.textTheme.labelLarge?.copyWith(
                              color: groupAuthorColor(message.who!, colors),
                              fontWeight: FontWeight.w700,
                            ),
                          ),
                        ),
                      if (message.quote case final quote?)
                        Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            Icon(Icons.reply, size: 14, color: textColor),
                            const SizedBox(width: 4),
                            Flexible(
                              child: Text(
                                quote,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: theme.textTheme.bodySmall?.copyWith(
                                  color: textColor,
                                ),
                              ),
                            ),
                          ],
                        ),
                      if (message.geo case final geo?)
                        Text(
                          'Геопозиция ±${geo.accuracyMeters} м\n${geo.coordinates}',
                          style: theme.textTheme.titleSmall?.copyWith(
                            color: textColor,
                          ),
                        ),
                      if (message.field is RouteNote)
                        RouteMessage(message: message, textColor: textColor)
                      else if (message.field case final field?)
                        FieldCard(
                          payload: field,
                          textColor: textColor,
                          votes: votes,
                          onVote: onVote,
                        ),
                      if (message.text.isNotEmpty)
                        Text(
                          message.text,
                          style: theme.textTheme.bodyLarge?.copyWith(
                            color: textColor,
                          ),
                        ),
                      const SizedBox(height: 6),
                      Wrap(
                        spacing: 6,
                        runSpacing: 2,
                        crossAxisAlignment: WrapCrossAlignment.center,
                        children: [
                          Text(
                            time,
                            style: theme.textTheme.labelMedium?.copyWith(
                              color: textColor,
                            ),
                          ),
                          if (starred)
                            Icon(
                              Icons.star_rounded,
                              size: 14,
                              color: textColor,
                              semanticLabel: 'В избранном',
                            ),
                          if (message.open)
                            Icon(
                              Icons.lock_open,
                              size: 14,
                              color: textColor,
                              semanticLabel: 'открытый текст',
                            ),
                          if (message.ttlSeconds > 0)
                            Icon(
                              Icons.timer_outlined,
                              size: 14,
                              color: textColor,
                            ),
                          if (mine)
                            Row(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                if (statusIcon != null) ...[
                                  Icon(statusIcon, size: 14, color: textColor),
                                  const SizedBox(width: 4),
                                ],
                                Flexible(
                                  child: Text(
                                    statusLabel,
                                    style: theme.textTheme.labelMedium
                                        ?.copyWith(color: textColor),
                                  ),
                                ),
                              ],
                            ),
                        ],
                      ),
                    ],
                  ),
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
