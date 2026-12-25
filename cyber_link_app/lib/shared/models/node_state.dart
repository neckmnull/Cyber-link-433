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

/// One member of the group reported in `GET /api/state`.
class GroupMember {
  const GroupMember({
    required this.index,
    required this.name,
    this.confirmed,
    this.lastSeenSeconds,
  });

  static List<GroupMember> listFrom(Object? source) {
    if (source is! List) return const <GroupMember>[];
    final seen = <int>{};
    final out = <GroupMember>[];
    for (final item in source) {
      if (item is! Map) continue;
      final rawIndex = item['i'];
      final rawName = item['n'];
      if (rawIndex is! int || rawIndex < 0 || rawIndex > 7) continue;
      if (rawName is! String) continue;
      final name = rawName.trim();
      if (name.isEmpty) continue;
      if (!seen.add(rawIndex)) continue;
      final confirmed = switch (item['in']) {
        final bool value => value,
        _ => null,
      };
      final lastSeenSeconds = switch (item['s']) {
        final int age when age >= 0 => age,
        _ => null,
      };
      out.add(
        GroupMember(
          index: rawIndex,
          name: name,
          confirmed: confirmed,
          lastSeenSeconds: lastSeenSeconds,
        ),
      );
    }
    return out;
  }

  final int index;
  final String name;

  /// Only reported to the creator; `false` means the member has not confirmed
  /// the invite or the new group key yet.
  final bool? confirmed;

  /// Seconds since this member was heard; null when not heard in this session.
  final int? lastSeenSeconds;
}

/// Active group reported in `GET /api/state`.
class GroupState {
  const GroupState({
    required this.name,
    required this.me,
    required this.members,
  });

  static GroupState? tryFromJson(Object? source) {
    if (source is! Map) return null;
    final rawName = source['name'];
    final rawMe = source['me'];
    if (rawName is! String) return null;
    final name = rawName.trim();
    if (name.isEmpty) return null;
    if (rawMe is! int || rawMe < 0 || rawMe > 7) return null;
    return GroupState(
      name: name,
      me: rawMe,
      members: GroupMember.listFrom(source['members']),
    );
  }

  final String name;
  final int me;
  final List<GroupMember> members;

  bool get isCreator => me == 0;
}

/// Somebody's nick and the number of the radio, as that radio tells them.
class Person {
  const Person(this.number, this.nick);

  static Person? tryFromJson(Object? source) => switch (source) {
    {'no': final int number, 'nick': final String nick}
        when number >= 0 && number <= 9999 =>
      Person(number, nick.trim()),
    _ => null,
  };

  /// 0: the radio got no number when it was flashed.
  final int number;
  final String nick;

  /// As on the screen of that radio, or '' without a number.
  String get id => number == 0 ? '' : '$number'.padLeft(4, '0');
}

enum SearchStep { asking, found, silent }

/// Looking for a radio by its number.
class NumberSearch {
  const NumberSearch(this.person, this.step, this.hops);

  static NumberSearch? tryFromJson(Object? source) {
    final person = Person.tryFromJson(source);
    if (person == null || source is! Map) return null;
    final step = switch (source['st']) {
      'ask' => SearchStep.asking,
      'found' => SearchStep.found,
      'none' => SearchStep.silent,
      _ => null,
    };
    final hops = source['hops'];
    return step == null
        ? null
        : NumberSearch(person, step, hops is int ? hops : 0);
  }

  final Person person;
  final SearchStep step;

  /// How many radios stand between.
  final int hops;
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
    this.group = false,
    this.who,
    this.got,
    this.of,
  });

  static List<NodeMessage> listFrom(Object? source) => <NodeMessage>[
    if (source is List)
      for (final item in source)
        if (item case {
          'id': final int id,
          'st': final String status,
          'text': final String text,
        })
          _fromEntry(item, id, status, text),
  ];

  static NodeMessage _fromEntry(
    Map<Object?, Object?> item,
    int id,
    String status,
    String text,
  ) {
    final incoming = status == 'rx' || status == 'sos';
    final beacon = status == 'sos' || status == 'sos_tx';
    final group = !beacon && item['g'] == true;
    final who = switch (item['who']) {
      final String value when group && incoming && value.trim().isNotEmpty =>
        value.trim(),
      _ => null,
    };
    final (got, of) = switch ((item['got'], item['of'])) {
      (final int g, final int o)
          when group && !incoming && g >= 0 && o >= 1 && g <= o && o <= 7 =>
        (g, o),
      _ => (null, null),
    };
    return NodeMessage(
      id,
      text,
      switch (status) {
        'tx_wait' => MessageStatus.transmitting,
        'tx_part' => MessageStatus.partial,
        'tx_fail' => MessageStatus.failed,
        'tx_ack' => MessageStatus.delivered,
        'rx' => MessageStatus.received,
        _ => MessageStatus.unknown,
      },
      incoming: incoming,
      beacon: beacon,
      old: item['old'] == true,
      open: item['open'] == true,
      group: group,
      who: who,
      got: got,
      of: of,
    );
  }

  final int id;
  final String text;
  final MessageStatus status;
  final bool incoming;
  final bool beacon;

  /// From before the radio was switched on; nobody knows its time.
  final bool old;

  /// Sent on air in open text without encryption.
  final bool open;

  /// True for group chat messages.
  final bool group;

  /// Author name of an incoming group message.
  final String? who;

  /// How many group members confirmed receipt; null when absent or invalid.
  final int? got;

  /// How many group members should confirm receipt; null when absent or invalid.
  final int? of;

  bool sameAs(NodeMessage other) =>
      beacon == other.beacon &&
      group == other.group &&
      id == other.id &&
      incoming == other.incoming &&
      who == other.who &&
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
    this.name = '',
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
    this.resuming = false,
    this.wifiSsid,
    this.wifiIdleMinutes,
    this.rssi,
    this.snr,
    this.batteryPercent,
    this.batteryMv,
    this.charging = false,
    this.lowBattery = false,
    this.groupSupported = false,
    this.group,
    this.invite,
    this.nick,
    this.number = 0,
    this.friend,
    this.search,
    this.caller,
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

    final hasGroupField = source.containsKey('group');
    final rawGroup = source['group'];
    final parsedGroup = GroupState.tryFromJson(rawGroup);
    final groupSupported =
        hasGroupField && (rawGroup == null || parsedGroup != null);
    final invite = switch (source['invite']) {
      final String value when value.trim().isNotEmpty => value.trim(),
      _ => null,
    };

    return NodeState(
      node: number('node'),
      name: string('name'),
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
      resuming: flag('resuming'),
      wifiSsid: switch (source['ssid']) {
        final String value when value.isNotEmpty => value,
        _ => null,
      },
      wifiIdleMinutes: switch (source['wifi_idle']) {
        final int minutes when minutes >= 0 && minutes <= 240 => minutes,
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
      batteryMv: flag('bat_present') && number('bat_mv') > 0
          ? number('bat_mv')
          : null,
      charging: flag('bat_chg'),
      lowBattery: flag('bat_low'),
      messages: NodeMessage.listFrom(source['msgs']),
      older: number('older'),
      groupSupported: groupSupported,
      group: parsedGroup,
      invite: groupSupported ? invite : null,
      nick: switch (source['nick']) {
        final String value => value,
        _ => null,
      },
      number: number('no'),
      friend: Person.tryFromJson(source['friend']),
      search: NumberSearch.tryFromJson(source['find']),
      caller: Person.tryFromJson(source['call']),
    );
  }

  /// Null when the radio did not say: neither a started nor a stopped beacon.
  final bool? sos;
  final int sosSent;
  final String range;
  final String rangeState;

  /// Spreading factor of LoRa: the far range is slower and more sensitive.
  int get spreadingFactor => range == 'far' ? 9 : 7;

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
  final bool resuming;
  final String? wifiSsid;
  final int? wifiIdleMinutes;
  final int node;

  /// Four signs the radio has drawn at its first start: they are on its screen
  /// and in the name of its Wi-Fi.
  final String name;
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
  final int? batteryMv;
  final bool charging;
  final bool lowBattery;
  final List<NodeMessage> messages;

  /// How many entries lie on the card before [messages]; 0 without a card.
  final int older;

  /// True when the firmware includes the `group` field in `/api/state`.
  final bool groupSupported;

  /// Active group, or null when not in a group (or on old firmware).
  final GroupState? group;

  /// Name of the group inviting this radio, or null when there is no invite.
  final String? invite;

  /// What the friend and those who look for this radio see; '' if not set, null
  /// if the firmware knows no nicks.
  final String? nick;

  /// By this number others find the radio; 0: it has none.
  final int number;

  /// What the paired radio has told about itself.
  final Person? friend;
  final NumberSearch? search;

  /// Has found this radio and wants to be friends.
  final Person? caller;

  /// Copy without conversation texts, group names or invites, kept only for
  /// lock-screen hardware fields after a session closes.
  NodeState withoutSecrets() => NodeState(
    node: node,
    name: name,
    peer: peer,
    vault: vault,
    e2ee: false,
    sas: '',
    pair: PairStep.idle,
    session: 0,
    peerKey: '',
    pod: pod,
    mtu: mtu,
    tamper: tamper,
    messages: <NodeMessage>[],
    sos: sos,
    sosSent: sosSent,
    range: range,
    rangeState: rangeState,
    relay: relay,
    relayed: relayed,
    hops: hops,
    hopLimit: hopLimit,
    lastRxSeconds: lastRxSeconds,
    keyDays: keyDays,
    keyAgeHours: keyAgeHours,
    callsign: callsign,
    powerMw: powerMw,
    rssi: rssi,
    snr: snr,
    batteryPercent: batteryPercent,
    batteryMv: batteryMv,
    charging: charging,
    lowBattery: lowBattery,
    groupSupported: groupSupported,
  );
}
