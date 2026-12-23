import 'message.dart';

enum VaultState { uninitialized, locked, armed, zeroized }

/// Step of the key exchange, in the firmware's order (security::PairState).
enum PairStep {
  idle,
  waitCommit,
  waitReveal,
  compare,
  awaitingPeer,
  done,
  intercepted,
}

/// One entry of the talk: of the radio's own list (the last 32 messages) or of
/// a page from its card.
class NodeMessage {
  const NodeMessage(
    this.id,
    this.text,
    this.status, {
    required this.incoming,
    this.beacon = false,
    this.old = false,
    this.open = false,
  });

  static List<NodeMessage> listFrom(Object? source) => <NodeMessage>[
    if (source is List)
      for (final item in source)
        if (item case {
          'id': final int id,
          'st': final String status,
          'text': final String text,
        })
          NodeMessage(
            id,
            text,
            switch (status) {
              'tx_wait' => MessageStatus.transmitting,
              'tx_fail' => MessageStatus.failed,
              'tx_ack' => MessageStatus.delivered,
              'rx' => MessageStatus.received,
              _ => MessageStatus.unknown,
            },
            incoming: status == 'rx' || status == 'sos',
            beacon: status == 'sos' || status == 'sos_tx',
            old: item['old'] == true,
            open: item['open'] == true,
          ),
  ];

  final int id;
  final String text;
  final MessageStatus status;
  final bool incoming;
  final bool beacon;

  /// From before the radio was switched on; nobody knows its time.
  final bool old;

  /// Sent on air in open text without encryption.
  final bool open;

  bool sameAs(NodeMessage other) =>
      beacon == other.beacon &&
      id == other.id &&
      incoming == other.incoming &&
      text == other.text;
}

/// `GET /api/state` as the firmware sends it (build_web_state_json in
/// firmware/src/chat_app.cpp).
class NodeState {
  const NodeState({
    required this.node,
    required this.peer,
    required this.vault,
    required this.e2ee,
    required this.sas,
    required this.pair,
    required this.session,
    required this.peerKey,
    required this.pod,
    required this.mtu,
    required this.tamper,
    required this.messages,
    this.older = 0,
    this.sos,
    this.sosSent = 0,
    this.range = '',
    this.rangeState = '',
    this.relay,
    this.relayed = 0,
    this.hops = 0,
    this.hopLimit = 10,
    this.lastRxSeconds,
    this.keyDays,
    this.keyAgeHours,
    this.callsign,
    this.powerMw,
    this.rssi,
    this.snr,
    this.batteryPercent,
    this.charging = false,
    this.lowBattery = false,
  });

  factory NodeState.fromJson(Object? source) {
    if (source is! Map) throw const FormatException('state is not an object');
    int number(String key) => switch (source[key]) {
      final num value when value.isFinite => value.toInt(),
      _ => 0,
    };
    String string(String key) => switch (source[key]) {
      final String value => value,
      _ => '',
    };
    bool flag(String key) => source[key] == true;

    return NodeState(
      node: number('node'),
      sos: switch (source['sos']) {
        final bool value => value,
        _ => null,
      },
      sosSent: number('sos_sent'),
      range: string('range'),
      rangeState: string('range_state'),
      relay: source['relay'] is bool ? flag('relay') : null,
      relayed: number('relayed'),
      hops: number('hops'),
      hopLimit: source['hop_limit'] is num
          ? number('hop_limit').clamp(1, 15)
          : 10,
      lastRxSeconds: switch (source['last_rx_s']) {
        final int age when age >= 0 => age,
        _ => null,
      },
      keyDays: switch (source['key_days']) {
        final int days when days >= 1 && days <= 30 => days,
        _ => null,
      },
      keyAgeHours: switch (source['key_age_h']) {
        final int hours when hours >= 0 => hours,
        _ => null,
      },
      callsign: switch (source['callsign']) {
        final String value => value,
        _ => null,
      },
      powerMw: switch (source['power_mw']) {
        final int mw when mw == 10 || mw == 1000 => mw,
        _ => null,
      },
      peer: number('peer'),
      vault: switch (source['vault']) {
        'Uninitialized' => VaultState.uninitialized,
        'Locked' => VaultState.locked,
        'Armed' => VaultState.armed,
        'Zeroized' => VaultState.zeroized,
        _ => throw const FormatException('unknown vault state'),
      },
      e2ee: flag('e2ee'),
      sas: string('sas'),
      pair: PairStep.values.elementAtOrNull(number('pair')) ?? PairStep.idle,
      session: number('session'),
      peerKey: string('peer_fp'),
      rssi: source['rssi'] is num ? number('rssi') : null,
      snr: source['snr'] is num ? number('snr') : null,
      pod: string('pod'),
      mtu: number('mtu'),
      tamper: string('tamper'),
      batteryPercent: flag('bat_present') ? number('bat_pct') : null,
      charging: flag('bat_chg'),
      lowBattery: flag('bat_low'),
      messages: NodeMessage.listFrom(source['msgs']),
      older: number('older'),
    );
  }

  /// Null when the radio did not say: neither a started nor a stopped beacon.
  final bool? sos;
  final int sosSent;
  final String range;
  final String rangeState;

  /// Whether the radio sends on the packets of others; null: its radio module
  /// cannot.
  final bool? relay;
  final int relayed;

  /// How many radios sent on the last packet of the second radio.
  final int hops;

  /// How many of them this radio allows, 1 to 15.
  final int hopLimit;
  final int? lastRxSeconds;
  final int? keyDays;
  final int? keyAgeHours;
  final String? callsign;
  final int? powerMw;
  final int node;
  final int peer;
  final VaultState vault;
  final bool e2ee;
  final String sas;
  final PairStep pair;

  /// Grows with every new set of keys, so a finished exchange can be told from
  /// the channel that was active before it.
  final int session;

  /// Fingerprint of the second radio's long-term key; empty without a channel.
  final String peerKey;

  /// Signal of the last received packet; null until there is one.
  final int? rssi;
  final int? snr;
  final String pod;
  final int mtu;
  final String tamper;

  /// Null when the radio runs from a cable and reports no battery.
  final int? batteryPercent;
  final bool charging;
  final bool lowBattery;
  final List<NodeMessage> messages;

  /// How many entries lie on the card before [messages]; 0 without a card.
  final int older;
}
