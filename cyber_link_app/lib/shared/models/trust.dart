import '../../core/backend/field_codec.dart';
import 'node_state.dart';

/// How far the second radio can be trusted, from evidence only.
enum PeerTrust {
  /// No agreed keys: nothing can be sent.
  none,

  /// The radio's long-term key is the one confirmed on this phone.
  verified,

  /// Keys agreed, but this phone never confirmed the check code.
  unverified,

  /// The long-term key differs from the confirmed one.
  changed,
}

PeerTrust peerTrustOf(NodeState? node, String? verifiedKey) {
  if (node == null || !node.e2ee) return PeerTrust.none;
  if (verifiedKey == null || node.peerKey.isEmpty) return PeerTrust.unverified;
  return node.peerKey == verifiedKey ? PeerTrust.verified : PeerTrust.changed;
}

extension PeerTrustX on PeerTrust {
  String get label => switch (this) {
    PeerTrust.none => 'Нет сопряжения',
    PeerTrust.verified => 'Проверен',
    PeerTrust.unverified => 'Не проверен',
    PeerTrust.changed => 'Другая рация',
  };

  String get explanation => switch (this) {
    PeerTrust.none =>
      'Ключей шифрования со второй рацией нет. Выполните сопряжение.',
    PeerTrust.verified =>
      'Ключ этой рации совпадает с тем, что подтверждён на этом телефоне '
          'сверкой кода.',
    PeerTrust.unverified =>
      'Код проверки сверяли не на этом телефоне. Повторите сопряжение и '
          'сверьте код здесь.',
    PeerTrust.changed =>
      'Ключ не совпадает с подтверждённым раньше: это другая рация или на ней '
          'создали новые ключи. Сверьте код заново.',
  };
}

/// A place the user marked; kept in memory only, like the conversation.
class FieldMark {
  const FieldMark(
    this.kind,
    this.lat,
    this.lon,
    this.accuracyMeters,
    this.time, {
    this.caption = '',
  });

  final String kind;
  final double lat;
  final double lon;
  final int accuracyMeters;
  final DateTime time;
  final String caption;

  String get title => caption.isEmpty ? kMarkLabels[kind] ?? kind : caption;
}
