import '../models/message.dart';

/// Semantic tone for status chips. Never the only channel of information:
/// every chip also carries text and an icon.
enum StatusTone { neutral, info, warning, success, danger }

StatusTone statusTone(MessageStatus status) => switch (status) {
  MessageStatus.failed => StatusTone.danger,
  MessageStatus.queued || MessageStatus.partial => StatusTone.warning,
  MessageStatus.delivered => StatusTone.success,
  _ => StatusTone.neutral,
};
