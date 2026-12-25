import 'dart:convert';
import 'dart:math';

import 'package:flutter/foundation.dart';

import '../../shared/models/message.dart';
import '../../shared/models/node_state.dart';
import 'field_codec.dart';
import 'node_transport.dart';
import 'wire_codec.dart';

enum SessionState { closed, locked, active }

/// One line of the event log. Holds no message text and no codes, so the log
/// can be shown and exported without exposing the conversation.
class RadioEvent {
  const RadioEvent(this.time, this.text, {this.warning = false});

  final DateTime time;
  final String text;
  final bool warning;
}

/// Talks to one radio: polls its state, keeps the conversation and sends queued
/// messages one at a time, because the firmware refuses a second message until
/// the first is acknowledged.
///
/// Commands return `null` on success or a ready-to-show Russian explanation.
class RadioBackend extends ChangeNotifier {
  RadioBackend(this._transport, {DateTime Function()? now})
    : _now = now ?? DateTime.now;

  static const String _noLink = 'Нет связи с рацией.';

  final NodeTransport _transport;
  final DateTime Function() _now;

  String get _epochMinutes =>
      '${_now().millisecondsSinceEpoch ~/ Duration.millisecondsPerMinute}';

  NodeState? _node;
  SessionState _session = SessionState.closed;
  String? _notice;
  int _failedPolls = 0;
  bool _online = false;
  bool _synced = false;
  int _unread = 0;
  int _groupUnread = 0;
  int _sequence = 0;

  final List<RadioEvent> _events = <RadioEvent>[];
  DateTime? _lastPoll;
  // Open packets never enter the private timeline or its location tools.
  final _alerts = <String>[];
  List<String> get alerts => List.unmodifiable(_alerts.reversed);
  void Function()? onIncoming;
  void Function()? onGroupIncoming;
  void Function()? onSosIncoming;
  int? _rttMs;
  int _pollsOk = 0;
  int _pollsFailed = 0;

  /// Key session at the moment the code was confirmed here; null when no
  /// confirmation is waiting for its keys.
  int? _confirmedAt;

  /// The second radio the queued direct messages are meant for.
  String _peerKey = '';

  /// The active group the queued group messages are meant for.
  ({String name, int me})? _groupKey;

  /// Changes whenever the conversation is wiped, so that work started before
  /// (a slow GPS fix, for example) does not reach the next session.
  int get epoch => _epoch;
  int _epoch = 0;

  /// Called with the fingerprint of the second radio's key once the keys of
  /// the exchange confirmed on this phone are in use.
  void Function(String peerKey)? onVerified;

  // Reopens the locked screen without asking the radio. Kept in memory only.
  String? _pin;

  List<ChatMessage> _messages = <ChatMessage>[];

  /// The radio's last message list, each entry tied to a local message id, and
  /// the open signals of that list.
  List<(NodeMessage, String)> _window = <(NodeMessage, String)>[];
  List<NodeMessage> _beacons = <NodeMessage>[];

  /// Place on the card of the first message shown here; 0: nothing before it.
  int _first = 0;
  bool _loadingOlder = false;
  bool _autoLoadingOlder = false;
  final Set<String> _urgent = <String>{};
  final Map<String, DateTime> _expires = <String, DateTime>{};

  /// Message given to the radio but not yet seen in its list. `confirmed` is
  /// false when the reply was lost and the radio may not have received it.
  ({String id, String wire, bool group, bool confirmed})? _handed;

  Future<void>? _inFlight;
  int _commands = 0;
  String? _lastBody;

  bool get isDemo => _transport.isDemo;
  bool get online => _online;
  NodeState? get node => _node;
  SessionState get session => _session;
  String? get notice => _notice;
  int get unreadCount => _unread;
  int get groupUnreadCount => _groupUnread;
  int get totalUnreadCount => _unread + _groupUnread;
  List<ChatMessage> get messages =>
      List.unmodifiable(_messages.where((m) => !m.group));
  List<ChatMessage> get groupMessages =>
      List.unmodifiable(_messages.where((m) => m.group));
  List<ChatMessage> get allMessages => List.unmodifiable(_messages);
  List<ChatMessage> messagesFor({required bool group}) =>
      group ? groupMessages : messages;
  bool get hasOlder => _first > 0;
  bool get loadingOlder => _loadingOlder || _autoLoadingOlder;
  List<RadioEvent> get events => List.unmodifiable(_events.reversed);
  DateTime? get lastPoll => _lastPoll;

  int? get rttMs => _rttMs;
  int get pollsOk => _pollsOk;
  int get pollsFailed => _pollsFailed;

  void _log(String text, {bool warning = false}) {
    _events.add(RadioEvent(DateTime.now(), text, warning: warning));
    if (_events.length > 200) _events.removeAt(0);
  }

  /// While true the phone keeps what is written and gives the radio nothing.
  /// SOS is not a message and goes out as always.
  bool get holding => _holding;
  bool _holding = false;

  set holding(bool on) {
    _holding = on;
    _log(on ? 'Отправка остановлена' : 'Отправка продолжена');
    notifyListeners();
    if (!on) refresh();
  }

  int get queueCount =>
      _messages.where((m) => m.status == MessageStatus.queued).length;

  // ------------------------------------------------------------------ polling

  Future<void> refresh() => _inFlight ??= _refresh().whenComplete(() {
    _inFlight = null;
  });

  Future<void> _refreshNow() async {
    await _inFlight;
    await refresh();
  }

  Future<void> _refresh() async {
    final commandsBefore = _commands;
    final watch = Stopwatch()..start();
    try {
      final reply = await _transport.get('/api/state');
      if (reply.code != 200) throw FormatException('HTTP ${reply.code}');
      _rttMs = watch.elapsedMilliseconds;
      _lastPoll = DateTime.now();
      _pollsOk++;
      // A command finished while this request was on its way: the snapshot may
      // be older than the command, the next poll will bring a fresh one.
      if (commandsBefore != _commands) return;
      if (!_online) _log('Связь с рацией есть');
      final changed = !_online || reply.body != _lastBody || _handed != null;
      var dropped = false;
      if (changed) {
        _apply(NodeState.fromJson(jsonDecode(reply.body)));
      } else if (_session != SessionState.closed &&
          _node?.group == null &&
          _messages.any((m) => m.group && m.status == MessageStatus.queued)) {
        _dropGroupQueue('Вы больше не в группе. Сообщение не отправлено.');
        dropped = true;
      }
      _failedPolls = 0;
      _online = true;
      _lastBody = _session == SessionState.closed ? null : reply.body;
      final expired = _removeExpired();
      if (changed || dropped || expired) notifyListeners();
      await _sendNext();
    } on Exception {
      _pollsFailed++;
      if (_removeExpired()) notifyListeners();
      // One lost reply is normal for a busy radio; two in a row is no link.
      if (++_failedPolls >= 2 && _online) {
        _online = false;
        _confirmedAt = null; // the radio may finish another exchange unseen
        _log('Связь с рацией потеряна', warning: true);
        notifyListeners();
      }
    }
  }

  void _apply(NodeState next) {
    final before = _node;
    _node = next;
    if (before != null) _logChanges(before, next);
    if (_confirmedAt case final session?) {
      if (next.pair == PairStep.done && next.e2ee && next.session > session) {
        _confirmedAt = null;
        if (next.peerKey.isNotEmpty) onVerified?.call(next.peerKey);
      } else if (next.pair != PairStep.awaitingPeer &&
          next.pair != PairStep.done) {
        _confirmedAt = null; // cancelled, timed out or started again
      }
    }
    if (next.vault != VaultState.armed) {
      _pin = null;
      if (_session != SessionState.closed) {
        _closeSession();
        _notice = 'Рация заблокирована или перезапущена. Введите PIN-код.';
      }
    }
    if (_session == SessionState.closed) {
      _node = next.withoutSecrets();
      return;
    }
    _merge(next.messages, next.older);
    if (next.peerKey.isNotEmpty) {
      if (_peerKey.isNotEmpty && _peerKey != next.peerKey) _dropQueue();
      _peerKey = next.peerKey;
    }
    final nextGroup = next.group;
    if (nextGroup == null) {
      if (_groupKey != null ||
          _messages.any((m) => m.group && m.status == MessageStatus.queued)) {
        _dropGroupQueue('Вы больше не в группе. Сообщение не отправлено.');
      }
      _groupKey = null;
    } else {
      final nextKey = (name: nextGroup.name, me: nextGroup.me);
      if (_groupKey != null && _groupKey != nextKey) {
        _dropGroupQueue('Группа сменилась. Проверьте, куда вы пишете.');
      }
      _groupKey = nextKey;
    }
  }

  /// Another radio was paired: it must not get what was written to the old one.
  void _dropQueue() {
    for (final m in [..._messages]) {
      if (!m.group && m.status == MessageStatus.queued) {
        _setStatus(
          m.id,
          MessageStatus.failed,
          error: 'Сопряжена другая рация. Проверьте, кому вы пишете.',
        );
      }
    }
  }

  /// The group disappeared or changed: queued messages must not go to another group.
  void _dropGroupQueue(String reason) {
    for (final m in [..._messages]) {
      if (m.group && m.status == MessageStatus.queued) {
        _setStatus(m.id, MessageStatus.failed, error: reason);
      }
    }
  }

  void _logChanges(NodeState before, NodeState next) {
    if (before.e2ee != next.e2ee) {
      next.e2ee
          ? _log('Защищённый канал установлен')
          : _log('Защищённый канал разорван', warning: true);
    }
    if (before.vault != next.vault) {
      _log(switch (next.vault) {
        VaultState.uninitialized => 'Ключи шифрования не созданы',
        VaultState.locked => 'Рация заблокирована',
        VaultState.armed => 'Рация разблокирована',
        VaultState.zeroized => 'Ключи шифрования удалены',
      }, warning: next.vault == VaultState.zeroized);
    }
    if (before.tamper != next.tamper) {
      _log(
        'Датчик вскрытия: ${next.tamper.isEmpty ? 'нет данных' : next.tamper}',
        warning: true,
      );
    }
    if (next.lowBattery && !before.lowBattery) {
      _log('Низкий заряд батареи', warning: true);
    }
    if (before.group == null && next.group != null) {
      _log('Группа подключена');
    } else if (before.group != null && next.group == null) {
      _log('Вы вышли из группы или группа закрыта');
    }
  }

  /// The radio's list only grows at the end and drops entries from the start.
  /// Message numbers restart after a reboot and repeat between the two radios,
  /// so entries are matched by position, not by number.
  void _merge(List<NodeMessage> all, int older) {
    // The radio first drops open signals, also from the middle: what is said
    // above is true for the signals and for the talk, each on its own.
    final beacons = [
      for (final item in all)
        if (item.beacon) item,
    ];
    final known = _beacons.length - _shift(_beacons, beacons);
    for (final item in beacons.skip(known)) {
      if (!item.incoming) continue;
      if (_alerts.length == 32) _alerts.removeAt(0);
      _alerts.add(item.text);
      if (_synced) (onSosIncoming ?? onIncoming)?.call();
    }
    _beacons = beacons;

    final next = [
      for (final item in all)
        if (!item.beacon) item,
    ];
    final shift = _shift([for (final (item, _) in _window) item], next);
    if (shift == _window.length) {
      // Nothing in common with the last answer. What came in between is on the
      // card: begin from here, and [loadOlder] brings it back in order.
      if (_window.isNotEmpty && older > 0) {
        _messages.removeWhere(
          (m) =>
              m.status != MessageStatus.queued &&
              m.id != _handed?.id &&
              m.error == null,
        );
      }
      _first = older;
    }
    final window = <(NodeMessage, String)>[];
    for (final (index, item) in next.indexed) {
      final String id;
      if (shift + index < _window.length) {
        final (previous, localId) = _window[shift + index];
        id = localId;
        if (previous.status != item.status ||
            (!previous.open && item.open) ||
            previous.got != item.got ||
            previous.of != item.of) {
          _setStatus(
            id,
            item.status,
            open: item.open ? true : null,
            got: item.got,
            of: item.of,
          );
        }
      } else if (!item.incoming &&
          _handed?.wire == item.text &&
          _handed?.group == item.group) {
        id = _handed!.id;
        _handed = null;
        _setStatus(
          id,
          item.status,
          nodeId: item.id,
          open: item.open,
          got: item.got,
          of: item.of,
        );
      } else {
        id = _addFrom(item, old: item.old || !_synced);
        if (item.incoming && _synced && _messages.last.field is! RoutePart) {
          if (item.group) {
            _groupUnread++;
            onGroupIncoming?.call();
            _log('Получено сообщение в группе №${item.id}');
          } else {
            _unread++;
            onIncoming?.call();
            _log('Получено сообщение №${item.id}');
          }
        }
      }
      window.add((item, id));
    }
    _window = window;
    _synced = true;

    final missing = _handed;
    _handed = null;
    if (missing != null && missing.confirmed) {
      _setStatus(
        missing.id,
        MessageStatus.failed,
        error: 'Рация приняла сообщение, но не передала его.',
      );
    }
  }

  /// Brings the previous page of the talk from the card of the radio.
  Future<String?> loadOlder() async {
    if (_loadingOlder || !hasOlder) return null;
    _loadingOlder = true;
    notifyListeners();
    final epoch = _epoch, before = _first;
    try {
      final reply = await _transport.post('/api/history', {
        'before': '$before',
      });
      if (epoch != _epoch || before != _first) return null;
      if (reply.code == 403) {
        _lostAccess();
        return null;
      }
      if (_isOk(reply)) {
        if (jsonDecode(reply.body)
            case {'first': final int first, 'msgs': final List<Object?> page}
            when first >= 0 && first < before) {
          final shown = _messages;
          _messages = <ChatMessage>[];
          for (final item in NodeMessage.listFrom(page)) {
            if (item.beacon) continue;
            _addFrom(item, old: true);
          }
          _messages.addAll(shown);
          _first = first;
          notifyListeners();
          return null;
        }
      }
      return 'Рация не смогла прочитать карту памяти.';
    } on FormatException {
      return 'Рация не смогла прочитать карту памяти.';
    } on Exception {
      return _noLink;
    } finally {
      _loadingOlder = false;
      notifyListeners();
    }
  }

  /// Loads up to [maxPages] older pages until the chosen chat has messages.
  Future<String?> loadOlderFor({required bool group, int maxPages = 3}) async {
    if (_loadingOlder || _autoLoadingOlder) return null;
    _autoLoadingOlder = true;
    notifyListeners();
    final epoch = _epoch;
    try {
      for (var page = 0; page < maxPages; page++) {
        if (_epoch != epoch ||
            !hasOlder ||
            messagesFor(group: group).isNotEmpty) {
          return null;
        }
        final before = _first;
        final error = await loadOlder();
        if (error != null || _first == before) return error;
      }
      return null;
    } finally {
      _autoLoadingOlder = false;
      notifyListeners();
    }
  }

  /// How many entries of [window] are no longer in [next].
  static int _shift(List<NodeMessage> window, List<NodeMessage> next) {
    bool continues(int shift) {
      final kept = window.length - shift;
      if (kept > next.length) return false;
      for (var i = 0; i < kept; i++) {
        if (!window[shift + i].sameAs(next[i])) return false;
      }
      return true;
    }

    var shift = 0;
    while (!continues(shift)) {
      shift++;
    }
    return shift;
  }

  Future<void> _sendNext() async {
    final node = _node;
    if (_session == SessionState.closed || node == null || _holding) return;
    if (_handed != null ||
        node.messages.any((m) => m.status == MessageStatus.transmitting)) {
      return;
    }
    final queued = _messages.where(
      (m) =>
          m.status == MessageStatus.queued &&
          (m.group ? node.group != null : node.e2ee),
    );
    if (queued.isEmpty) return;
    final item = queued.firstWhere(
      (m) => _urgent.contains(m.id),
      orElse: () => queued.first,
    );
    _handed = (
      id: item.id,
      wire: item.wire,
      group: item.group,
      confirmed: false,
    );
    try {
      final reply = await _transport.post('/api/send', {
        'msg': item.wire,
        if (item.group) 'group': '1',
      });
      if (_handed?.id != item.id) return; // history was wiped meanwhile
      if (_isOk(reply)) {
        _log(
          '${item.group ? 'Сообщение группы' : 'Сообщение'} передано рации '
          '(${utf8Length(item.wire)} байт)',
        );
        _handed = (
          id: item.id,
          wire: item.wire,
          group: item.group,
          confirmed: true,
        );
        _setStatus(item.id, MessageStatus.transmitting);
      } else {
        _handed = null;
        if (reply.code == 403) return _lostAccess();
        if (reply.body.contains('Ждём ACK')) return;
        final error = reply.code == 409 && reply.body.trim().isNotEmpty
            ? reply.body.trim()
            : explainReply(reply);
        _setStatus(item.id, MessageStatus.failed, error: error);
      }
      notifyListeners();
    } on Exception {
      // Reply lost: the next poll shows whether the radio has the message.
    }
  }

  // ------------------------------------------------------------- conversation

  /// The firmware rejects control characters, line breaks included.
  static final RegExp _controls = RegExp(r'[\x00-\x1F\x7F-\x9F]+');

  final _tapClock = Stopwatch();
  (String, String?, int, bool)? _lastSend;

  bool _duplicate(String text, String? reply, int ttl, bool group) {
    final key = (text, reply, ttl, group);
    if (_lastSend == key && _tapClock.elapsedMilliseconds < 400) return true;
    _lastSend = key;
    _tapClock
      ..reset()
      ..start();
    return false;
  }

  void send(
    String text, {
    ChatMessage? replyTo,
    int ttlSeconds = 0,
    bool urgent = false,
    bool group = false,
  }) {
    if (_session == SessionState.closed) return;
    final clean = text.replaceAll(_controls, ' ').trim();
    if (clean.isEmpty || _duplicate(clean, replyTo?.id, ttlSeconds, group)) {
      return;
    }
    final ttl = ttlSeconds > 0 ? '@TTL$ttlSeconds ' : '';
    final budget = textLimit - utf8Length(ttl);
    final reply = replyTo == null
        ? ''
        : encodeReply(replyTo.nodeId, replyTo.preview, maxBytes: budget - 24);
    final parts = splitText(clean, budget, firstPrefix: reply);
    if (urgent) {
      // A repeated alarm replaces the one still waiting instead of piling up.
      _messages.removeWhere(
        (m) =>
            m.status == MessageStatus.queued &&
            m.group == group &&
            _urgent.contains(m.id) &&
            m.field == null && // a medevac card is not an old alarm
            m.id != _handed?.id,
      );
    }
    for (final part in parts) {
      final id = _add(
        '$ttl$part',
        MessageStatus.queued,
        incoming: false,
        group: group,
      );
      if (urgent) _urgent.add(id);
    }
    notifyListeners();
    refresh();
  }

  /// Bytes of text that fit into one radio packet; 17 go to encryption.
  int get textLimit {
    final mtu = _node?.mtu ?? 0;
    return mtu > 100 ? min(160, mtu - 17) : 160;
  }

  /// Queues a check-in, poll, sketch or medevac. A part of one means nothing
  /// to the receiver, so it is never split: false when it does not fit.
  bool sendField(String wire, {bool urgent = false, bool group = false}) {
    wire = wire.replaceAll(_controls, ' ');
    if (_session == SessionState.closed) return false;
    if (utf8Length(wire) > textLimit) return false;
    if (_duplicate(wire, null, 0, group)) return true;
    final id = _add(wire, MessageStatus.queued, incoming: false, group: group);
    if (urgent) _urgent.add(id);
    notifyListeners();
    refresh();
    return true;
  }

  void retry(String id) {
    if (!_messages.any((m) => m.id == id && !m.incoming && m.status.canRetry)) {
      return;
    }
    // Untie the failed radio entry, or the next poll would fail it again.
    _window = <(NodeMessage, String)>[
      for (final (item, local) in _window) (item, local == id ? '' : local),
    ];
    _setStatus(
      id,
      MessageStatus.queued,
      clearCounts: true,
      createdAt: DateTime.now(),
    );
    notifyListeners();
    refresh();
  }

  /// Takes a message out of the queue before the radio gets it.
  bool cancel(String id) {
    final index = _messages.indexWhere(
      (m) =>
          m.id == id && m.status == MessageStatus.queued && m.id != _handed?.id,
    );
    if (index < 0) return false;
    _messages.removeAt(index);
    _urgent.remove(id);
    _log('Сообщение убрано из очереди');
    notifyListeners();
    return true;
  }

  void clearQueue() {
    for (final m in [..._messages]) {
      if (m.status == MessageStatus.queued) cancel(m.id);
    }
  }

  /// Times [count] state requests; null marks a request without a reply.
  Future<List<int?>> ping({int count = 5}) async {
    final results = <int?>[];
    for (var i = 0; i < count; i++) {
      final watch = Stopwatch()..start();
      try {
        final reply = await _transport.get('/api/state');
        results.add(reply.code == 200 ? watch.elapsedMilliseconds : null);
      } on Exception {
        results.add(null);
      }
    }
    final lost = results.where((r) => r == null).length;
    _log(
      'Проверка связи: ответов ${count - lost} из $count',
      warning: lost > 0,
    );
    notifyListeners();
    return results;
  }

  void delete(String id) {
    _messages.removeWhere((m) => m.id == id);
    notifyListeners();
  }

  void clearHistory() {
    _messages = <ChatMessage>[];
    _first = 0;
    _lastSend = null;
    _unread = 0;
    _groupUnread = 0;
    notifyListeners();
  }

  void markRead({bool group = false}) {
    if (group) {
      if (_groupUnread == 0) return;
      _groupUnread = 0;
    } else {
      if (_unread == 0) return;
      _unread = 0;
    }
    notifyListeners();
  }

  String _addFrom(NodeMessage item, {required bool old}) => _add(
    item.text,
    item.status,
    incoming: item.incoming,
    nodeId: item.id,
    old: old,
    open: item.open,
    group: item.group,
    who: item.who,
    got: item.got,
    of: item.of,
  );

  String _add(
    String wire,
    MessageStatus status, {
    required bool incoming,
    int nodeId = 0,
    bool old = false,
    bool open = false,
    bool group = false,
    String? who,
    int? got,
    int? of,
  }) {
    final content = parseWire(wire);
    final message = ChatMessage(
      id: 'm${_sequence++}',
      wire: wire,
      text: content.text,
      createdAt: DateTime.now(),
      status: status,
      incoming: incoming,
      nodeId: nodeId,
      old: old,
      open: open,
      group: group,
      who: who,
      got: got,
      of: of,
      quote: content.quote,
      geo: content.geo,
      ttlSeconds: content.ttlSeconds,
      field: content.field,
    );
    _messages.add(message);
    _startExpiry(message);
    return message.id;
  }

  void _setStatus(
    String id,
    MessageStatus status, {
    String? error,
    int? nodeId,
    bool? open,
    int? got,
    int? of,
    DateTime? createdAt,
    bool clearCounts = false,
  }) {
    final index = _messages.indexWhere((m) => m.id == id);
    if (index < 0) return;
    final previous = _messages[index].status;
    if (previous != status && !_messages[index].incoming) {
      final number = nodeId ?? _messages[index].nodeId;
      final prefix = _messages[index].group ? 'Сообщение группы' : 'Сообщение';
      if (status == MessageStatus.delivered) {
        _log('$prefix №$number доставлено');
      } else if (status == MessageStatus.partial) {
        _log('$prefix №$number дошло не всем', warning: true);
      } else if (status == MessageStatus.failed) {
        _log('$prefix №$number не доставлено', warning: true);
      }
    }
    _messages[index] = _messages[index].withStatus(
      status,
      error: error,
      nodeId: nodeId,
      open: open,
      got: got,
      of: of,
      createdAt: createdAt,
      clearCounts: clearCounts,
    );
    _startExpiry(_messages[index]);
  }

  void _startExpiry(ChatMessage message) {
    if (message.ttlSeconds == 0 ||
        (!message.incoming &&
            message.status != MessageStatus.delivered &&
            message.status != MessageStatus.partial)) {
      return;
    }
    _expires[message.id] ??= DateTime.now().add(
      Duration(seconds: message.ttlSeconds),
    );
  }

  bool _removeExpired() {
    final now = DateTime.now();
    final expired = <String>{
      for (final entry in _expires.entries)
        if (!now.isBefore(entry.value)) entry.key,
    };
    if (expired.isEmpty) return false;
    _expires.removeWhere((id, _) => expired.contains(id));
    _messages.removeWhere((m) => expired.contains(m.id));
    return true;
  }

  // ------------------------------------------------------------------ session

  Future<String?> provision(String code, String duressCode) async {
    final error = await _command('/api/provision', {
      'pin1': code,
      'pin2': duressCode,
      'min': _epochMinutes,
    });
    if (error == null) await _open(code, freshVault: true);
    return error;
  }

  Future<String?> unlock(String code) async {
    final node = _node;
    if (node == null || !_online) return _noLink;
    if (node.vault == VaultState.armed && _pin == code) {
      await _open(code, freshVault: false);
      return null;
    }
    // Any other code goes to the radio even while it is open: it counts wrong
    // ones, and the duress code has to work there too.
    final error = await _command('/api/pin', {
      'pin': code,
      'min': _epochMinutes,
    });
    if (error == null) {
      await _open(code, freshVault: true);
    } else {
      _lastBody = null;
      await _refreshNow();
    }
    return error;
  }

  Future<void> _open(String? code, {required bool freshVault}) async {
    // After unlocking, only the radio decides which history is shown. Keeping
    // the old one would expose a person who entered the duress code.
    if (freshVault) _wipe();
    _pin = code;
    _notice = null;
    _session = SessionState.active;
    _log('Сеанс открыт');
    _lastBody = null;
    await _refreshNow();
    notifyListeners();
  }

  void lock() {
    if (_session != SessionState.active) return;
    _session = SessionState.locked;
    _log('Приложение заблокировано');
    notifyListeners();
  }

  void logout() {
    _closeSession();
    notifyListeners();
  }

  void _closeSession() {
    if (_session != SessionState.closed) _log('Сеанс завершён');
    _session = SessionState.closed;
    _confirmedAt = null;
    _notice = null;
    _pin = null;
    _lastBody = null;
    _node = _node?.withoutSecrets();
    _wipe();
  }

  /// The radio no longer accepts this phone: locked, rebooted or opened by
  /// another one. The next poll may take a while, the chat closes now.
  void _lostAccess() {
    _closeSession();
    _notice =
        'Рация заблокирована или открыта на другом телефоне. '
        'Введите PIN-код.';
    notifyListeners();
  }

  void _wipe() {
    _epoch++;
    _holding = false;
    _peerKey = '';
    _groupKey = null;
    _messages = <ChatMessage>[];
    _lastSend = null;
    _window = <(NodeMessage, String)>[];
    _beacons = <NodeMessage>[];
    _first = 0;
    _urgent.clear();
    _expires.clear();
    _handed = null;
    _synced = false;
    _unread = 0;
    _groupUnread = 0;
    // The log would tell someone who forced the duress code what came before.
    _events.clear();
    _alerts.clear();
  }

  // ----------------------------------------------------------------- commands

  Future<String?> startPairing({required bool nearby}) async {
    final error = await _command('/api/pair', {
      'mode': nearby ? 'prox' : 'radio',
    });
    _log(
      error == null
          ? 'Запущено сопряжение (${nearby ? 'Wi-Fi 2,4 ГГц' : 'радио 433 МГц'})'
          : 'Сопряжение не запущено: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> resumeLink() async {
    final error = await _command('/api/pair', {'mode': 'resume'});
    _log(
      error == null
          ? 'Запущено восстановление связи со второй рацией'
          : 'Не удалось восстановить связь: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> setWifiSettings({
    required String ssid,
    required String password,
    required int idleMinutes,
  }) async {
    final error = await _command('/api/wifi', {
      'ssid': ssid,
      'pass': password,
      'idle': '$idleMinutes',
    });
    _log(
      error == null
          ? 'Настройки Wi-Fi рации обновлены'
          : 'Не удалось обновить настройки Wi-Fi: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> cancelPairing() async {
    _confirmedAt = null;
    final error = await _command('/api/sas', {'ok': '0'});
    await _refreshNow();
    return error;
  }

  Future<String?> answerSas({required bool matches}) async {
    final session = _node?.session ?? 0;
    final error = await _command('/api/sas', {'ok': matches ? '1' : '0'});
    if (error == null && matches) _confirmedAt = session;
    if (error == null) {
      _log(
        matches
            ? 'Код проверки подтверждён на этом телефоне'
            : 'Сопряжение отклонено на этом телефоне',
        warning: !matches,
      );
    }
    _lastBody = null; // apply the next snapshot even if it looks the same
    await _refreshNow();
    return error;
  }

  /// Closes the radio itself: it needs the code again, on its own buttons too.
  Future<String?> lockRadio() async {
    final error = await _command('/api/lock');
    if (error == null) {
      _closeSession(); // now, not after the next poll: the link may be gone
      notifyListeners();
    }
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> setSos(bool active, {String? message}) async {
    if (_session != SessionState.active || !_online) return _noLink;
    final error = await _command('/api/sos', {
      'active': active ? '1' : '0',
      if (active && message != null) 'msg': message,
    });
    await _refreshNow();
    if (_session == SessionState.active &&
        _failedPolls == 0 &&
        _node?.sos == active) {
      return null;
    }
    return error ?? 'Не удалось проверить состояние маяка. Проверьте рацию.';
  }

  bool _requestingRange = false;

  Future<String?> setRange(String range) async {
    if (_requestingRange ||
        !_online ||
        _session != SessionState.active ||
        (range != 'near' && range != 'far')) {
      return 'Смена дальности недоступна.';
    }
    _requestingRange = true;
    try {
      final error = await _command('/api/radio', {'range': range});
      await _refreshNow();
      return error;
    } finally {
      _requestingRange = false;
    }
  }

  Future<String?> setRelay({required bool on}) async {
    final error = await _command('/api/radio', {'relay': on ? 'on' : 'off'});
    await _refreshNow();
    return error;
  }

  Future<String?> setHopLimit(int limit) async {
    final error = await _command('/api/radio', {'hops': '$limit'});
    await _refreshNow();
    return error;
  }

  Future<String?> setKeyDays(int days) async {
    final error = await _command('/api/radio', {'key_days': '$days'});
    await _refreshNow();
    return error;
  }

  Future<String?> setCallsign(String callsign) async {
    final error = await _command('/api/radio', {
      'callsign': callsign.toUpperCase(),
    });
    await _refreshNow();
    return error;
  }

  Future<String?> _people(String path, Map<String, String> fields) async {
    final error = await _command(path, fields);
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  /// The friend gets it over the radio, others when they look for the number.
  Future<String?> setNick(String nick) => _people('/api/radio', {'nick': nick});

  Future<String?> findRadio(String number) =>
      _people('/api/find', {'do': 'find', 'no': number});

  /// Asks the found radio to pair.
  Future<String?> callFound() => _people('/api/find', {'do': 'call'});

  Future<String?> answerCall({required bool accept}) =>
      _people('/api/find', {'do': accept ? 'accept' : 'decline'});

  Future<String?> createGroup(String name, String myName) async {
    final nameErr = validateGroupName(name);
    if (nameErr != null) return nameErr;
    final meErr = validateGroupName(myName);
    if (meErr != null) return meErr;
    final error = await _command('/api/group', {
      'do': 'create',
      'name': name.trim(),
      'me': myName.trim(),
    });
    _log(
      error == null ? 'Группа создана' : 'Не удалось создать группу: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> inviteToGroup(String memberName) async {
    final nameErr = validateGroupName(memberName);
    if (nameErr != null) return nameErr;
    final error = await _command('/api/group', {
      'do': 'invite',
      'name': memberName.trim(),
    });
    _log(
      error == null
          ? 'Приглашение в группу отправлено'
          : 'Не удалось пригласить в группу: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> answerInvite({required bool accept}) async {
    final error = await _command('/api/group', {
      'do': accept ? 'accept' : 'decline',
    });
    _log(
      error == null
          ? (accept
                ? 'Приглашение в группу принято'
                : 'Приглашение в группу отклонено')
          : 'Не удалось ответить на приглашение: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> removeFromGroup(int memberIndex) async {
    if (memberIndex < 0 || memberIndex > 7) {
      return 'Неверный номер участника.';
    }
    final error = await _command('/api/group', {
      'do': 'remove',
      'name': '$memberIndex',
    });
    _log(
      error == null
          ? 'Участник №$memberIndex исключён из группы'
          : 'Не удалось исключить участника: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> leaveGroup() async {
    final error = await _command('/api/group', {'do': 'leave'});
    _log(
      error == null ? 'Выход из группы' : 'Не удалось выйти из группы: $error',
      warning: error != null,
    );
    _lastBody = null;
    await _refreshNow();
    return error;
  }

  Future<String?> setSilent({required bool silent}) =>
      _command('/api/stealth', {'silent': silent ? '1' : '0'});

  Future<String?> testSignal() => _command('/api/haptic_test');

  Future<String?> zeroize() async {
    final error = await _command('/api/zeroize', {'confirm': 'ZEROIZE'});
    if (error != null) return error;
    _closeSession();
    _notice = 'Ключи удаляются, рация отключает Wi-Fi.';
    notifyListeners();
    return null;
  }

  Future<String?> _command(
    String path, [
    Map<String, String> fields = const <String, String>{},
  ]) async {
    try {
      final reply = await _transport.post(path, fields);
      if (reply.code == 409 &&
          (path == '/api/sos' ||
              path == '/api/radio' ||
              path == '/api/group' ||
              path == '/api/find' ||
              path == '/api/pair') &&
          reply.body.trim().isNotEmpty) {
        return reply.body.trim();
      }
      if (reply.code == 400 &&
          path == '/api/wifi' &&
          reply.body.trim().isNotEmpty) {
        return reply.body.trim();
      }
      if (reply.code == 403 &&
          path != '/api/pin' &&
          path != '/api/provision' &&
          _session != SessionState.closed) {
        _lostAccess();
      }
      return _isOk(reply) ? null : explainReply(reply);
    } on Exception {
      return _noLink;
    } finally {
      _commands++;
    }
  }

  static bool _isOk(NodeReply reply) => reply.code >= 200 && reply.code < 300;
}

/// Turns the firmware's terse refusals into plain Russian.
String explainReply(NodeReply reply) {
  final text = reply.body;
  if (RegExp(r'Неверный PIN \((\d+)/(\d+)\)').firstMatch(text)
      case final match?) {
    final left = int.parse(match[2]!) - int.parse(match[1]!);
    return 'Неверный PIN-код. Осталось попыток: $left, затем ключи будут удалены.';
  }
  if (reply.code == 501) return 'Прошивка рации не поддерживает это действие.';
  if (text.contains('лимит PIN')) {
    return 'Превышено число попыток. Ключи удалены.';
  }
  if (text.contains('PIN >= 4') || text.contains('ровно 4')) {
    return 'Задайте два разных PIN-кода по 4 цифры.';
  }
  if (text.contains('уже созданы')) {
    return 'В рации уже есть ключи. Сначала удалите их.';
  }
  if (text.contains('спарьте')) return 'Сопряжение не выполнено.';
  if (text.contains('разблокируйте')) return 'Сначала введите PIN-код.';
  if (text.contains('длина') || text.contains('MTU')) {
    return 'Сообщение слишком длинное для радио.';
  }
  return 'Рация отклонила команду. Повторите попытку.';
}
