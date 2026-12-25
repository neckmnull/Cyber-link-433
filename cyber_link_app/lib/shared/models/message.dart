import '../../core/backend/field_codec.dart';

/// Transmission states reported by the radio. No timer ever advances them.
enum MessageStatus {
  queued,
  transmitting,
  partial,
  delivered,
  failed,
  received,
  unknown,
}

extension MessageStatusX on MessageStatus {
  String get label => switch (this) {
    MessageStatus.queued => 'В очереди',
    MessageStatus.transmitting => 'Передаётся',
    MessageStatus.partial => 'Дошло не всем',
    MessageStatus.delivered => 'Доставлено',
    MessageStatus.failed => 'Не доставлено',
    MessageStatus.received => 'Получено',
    MessageStatus.unknown => 'Статус неизвестен',
  };

  bool get canRetry =>
      this == MessageStatus.failed ||
      this == MessageStatus.unknown ||
      this == MessageStatus.partial;

  String get explanation => switch (this) {
    MessageStatus.queued =>
      'Хранится в телефоне. Будет отправлено, когда рация освободится.',
    MessageStatus.transmitting =>
      'Передано в эфир. Ожидается подтверждение приёма.',
    MessageStatus.partial => 'Не все участники группы подтвердили приём.',
    MessageStatus.delivered => 'Приём подтверждён.',
    MessageStatus.received => 'Сообщение принято рацией.',
    MessageStatus.unknown => 'Рация не сообщила результат передачи.',
    MessageStatus.failed => 'Приём не подтверждён.',
  };
}

class GeoPoint {
  const GeoPoint(this.lat, this.lon, this.accuracyMeters);

  final double lat;
  final double lon;
  final int accuracyMeters;

  String get coordinates =>
      '${lat.toStringAsFixed(5)}, ${lon.toStringAsFixed(5)}';
}

class ChatMessage {
  const ChatMessage({
    required this.id,
    required this.wire,
    required this.text,
    required this.createdAt,
    required this.status,
    required this.incoming,
    this.nodeId = 0,
    this.old = false,
    this.open = false,
    this.group = false,
    this.who,
    this.got,
    this.of,
    this.quote,
    this.geo,
    this.ttlSeconds = 0,
    this.field,
    this.error,
  });

  final String id;

  /// Exactly what goes on air, including service prefixes.
  final String wire;
  final String text;
  final DateTime createdAt;
  final MessageStatus status;
  final bool incoming;

  /// Number assigned by the radio (can be 0, e.g. the first group message).
  final int nodeId;

  /// Comes from the card of the radio: [createdAt] is not its time.
  final bool old;

  /// Sent on air in open text without encryption.
  final bool open;

  /// True for group chat messages.
  final bool group;

  /// Author name for incoming group messages.
  final String? who;

  /// How many group members confirmed receipt; null when absent or invalid.
  final int? got;

  /// How many group members should confirm receipt; null when absent or invalid.
  final int? of;
  final String? quote;
  final GeoPoint? geo;
  final int ttlSeconds;

  /// Check-in, poll, sketch and other field formats; null for plain text.
  final FieldPayload? field;
  final String? error;

  /// A reply that votes in a poll: the chosen option, else null.
  String? get vote => quote != null && text.startsWith(kVotePrefix)
      ? text.substring(kVotePrefix.length).trim()
      : null;

  String get preview => field != null
      ? field!.preview
      : geo == null
      ? text
      : text.isEmpty
      ? 'Геопозиция'
      : 'Геопозиция: $text';

  ChatMessage withStatus(
    MessageStatus status, {
    String? error,
    int? nodeId,
    bool? open,
    int? got,
    int? of,
    DateTime? createdAt,
    bool clearCounts = false,
  }) => ChatMessage(
    id: id,
    wire: wire,
    text: text,
    createdAt: createdAt ?? this.createdAt,
    status: status,
    incoming: incoming,
    nodeId: nodeId ?? this.nodeId,
    old: old && status != MessageStatus.queued, // sent again now
    open: open ?? this.open,
    group: group,
    who: who,
    got: clearCounts ? null : (got ?? this.got),
    of: clearCounts ? null : (of ?? this.of),
    quote: quote,
    geo: geo,
    ttlSeconds: ttlSeconds,
    field: field,
    error: error,
  );
}
