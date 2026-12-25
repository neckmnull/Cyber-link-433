import 'dart:convert';

import 'node_transport.dart';
import 'wire_codec.dart';

class _DemoMember {
  _DemoMember(this.index, this.name, {this.confirmed = true, this.lastSeen});

  final int index;
  final String name;
  bool confirmed;
  DateTime? lastSeen;
}

class _DemoGroup {
  _DemoGroup(this.name, this.me, this.members);

  final String name;
  final int me;
  final List<_DemoMember> members;
}

/// A pretend radio with a pretend peer. It follows the firmware's rules, so the
/// whole path (codes, pairing, sending) can be tried without hardware.
class DemoNodeTransport implements NodeTransport {
  DemoNodeTransport({
    this.vault = 'Uninitialized',
    DateTime Function()? now,
    this.invite,
    this.nick = '',
  }) : _now = now ?? DateTime.now;

  final DateTime Function() _now;
  DateTime? lastRx;

  /// Null: a radio with older firmware, which knows no nicks.
  String? nick;

  /// Who answers when the number is looked for; the first one is the friend.
  final Map<int, String> people = {2: 'Anya', 21: 'Ira'};
  int? _wanted;
  String _found = '';
  Map<String, Object?>? _friend;

  /// Somebody has found this radio and wants to pair.
  ({int number, String nick})? caller;

  bool relay = true;
  int hopLimit = 10;
  int keyDays = 7;
  int? keyAgeHours = 0;
  String callsign = '';
  int get powerMw => callsign.isEmpty ? 10 : 1000;
  bool resuming = false;
  String wifiSsid = 'CL433-K7F3';
  String wifiPass = 'cyberlink1234';
  int wifiIdleMinutes = 15;
  DateTime? _nextBeacon;
  String _beacon = '';
  int _sent = 0;
  String range = 'near';
  String rangeState = 'ok';
  String? _requested;
  String? _duress;

  void receiveSos(String text) =>
      messages.add({'id': _peerId++, 'st': 'sos', 'text': text});

  void _tick() {
    final next = _nextBeacon;
    if (next != null && !_now().isBefore(next)) {
      final count = 1 + _now().difference(next).inSeconds ~/ 30;
      _nextBeacon = next.add(Duration(seconds: count * 30));
      _sent += count;
      for (var i = 0; i < count && i < 32; i++) {
        messages.add({'id': _nextId++, 'st': 'sos_tx', 'text': _beacon});
      }
    }
    if (messages.length > 32) messages.removeRange(0, messages.length - 32);
  }

  void _erase() {
    vault = 'Zeroized';
    _authorized = e2ee = waitingSas = _searching = _peerConfirming = false;
    resuming = false;
    _nextBeacon = lastRx = null;
    _requested = _duress = null;
    _sent = _failedPins = 0;
    keyDays = 7;
    keyAgeHours = 0;
    callsign = '';
    if (nick != null) nick = '';
    _wanted = caller = _friend = null;
    rangeState = 'ok';
    _group = null;
    invite = null;
    _repliedGroupIds.clear();
    messages.clear();
  }

  String vault;
  bool e2ee = false;
  bool waitingSas = false;
  bool peerReachable = true;

  /// Optional override for how many group members answer (0..7); null follows
  /// [peerReachable] (all others answer when true, none when false).
  int? groupReachableCount;
  String peerKey = '1a2b-3c4d-5e6f-7a8b';
  final List<Map<String, Object?>> messages = <Map<String, Object?>>[];
  String _pin = '1234';
  int _nextId = 1;
  int _peerId = 1;
  int _failedPins = 0;
  bool _authorized = false;
  int _session = 0;
  bool _searching = false;
  bool _peerConfirming = false;
  _DemoGroup? _group;
  String? invite;
  List<String> _inviteMembers = const <String>['Лев', 'Аня'];
  String _inviteMyName = 'Вы';
  final Set<int> _repliedGroupIds = <int>{};

  @override
  bool get isDemo => true;

  bool get _open => vault == 'Armed' && _authorized;

  void receive(String text, {bool? open}) {
    lastRx = _now();
    messages.add({
      'id': _peerId++,
      'st': 'rx',
      'text': text,
      if (open ?? callsign.isNotEmpty) 'open': true,
    });
  }

  void receiveGroup(String who, String text, {bool? open}) {
    if (_group case final group?) {
      for (final member in group.members) {
        if (member.name == who) member.lastSeen = _now();
      }
    }
    messages.add({
      'id': _peerId++,
      'st': 'rx',
      'g': true,
      'who': who,
      'text': text,
      if (open ?? callsign.isNotEmpty) 'open': true,
    });
  }

  /// Presents a pending group invitation for demo or testing.
  void offerInvite(
    String groupName, {
    List<String> existingMembers = const <String>['Лев', 'Аня'],
    String myName = 'Вы',
  }) {
    invite = groupName;
    _inviteMembers = List<String>.of(existingMembers);
    _inviteMyName = myName;
  }

  @override
  Future<NodeReply> get(String path) async {
    _tick();
    final body = jsonEncode({
      if (_open) ...{
        'sos': _nextBeacon != null,
        'sos_sent': _sent,
        'range': range,
        'range_state': rangeState,
        'relay': relay,
        'relayed': 0,
        'hops': 0,
        'hop_limit': hopLimit,
        'key_days': keyDays,
        if (keyAgeHours != null) 'key_age_h': keyAgeHours,
        'callsign': callsign,
        'power_mw': powerMw,
        'last_rx_s': lastRx == null
            ? null
            : _now().difference(lastRx!).inSeconds,
        if (lastRx != null) ...{
          'rssi': -74 - _peerId * 5 % 13,
          'snr': 9 - _peerId % 4,
        },
        'group': _group == null
            ? null
            : {
                'name': _group!.name,
                'me': _group!.me,
                'members': [
                  for (final m in _group!.members)
                    {
                      'i': m.index,
                      'n': m.name,
                      if (_group!.me == 0 && m.index != 0) 'in': m.confirmed,
                      if (m.lastSeen != null)
                        's': _now().difference(m.lastSeen!).inSeconds,
                    },
                ],
              },
        'invite': invite ?? '',
        if (nick != null) ...{
          'no': 17,
          'nick': nick,
          if (e2ee && nick!.isNotEmpty)
            'friend': _friend ?? {'no': 2, 'nick': people[2]},
          if (_wanted != null)
            'find': {
              'no': _wanted,
              'nick': people[_wanted] ?? '',
              'hops': 0,
              'st': _found,
            },
          if (caller case final caller?)
            'call': {'no': caller.number, 'nick': caller.nick},
        },
      },
      'node': 1,
      'name': 'K7F3',
      'peer': 2,
      'vault': vault == 'Armed' && !_authorized ? 'Locked' : vault,
      'e2ee': _open && e2ee,
      'pair': !_open
          ? 0
          : _searching
          ? 1
          : waitingSas
          ? 3
          : _peerConfirming
          ? 4
          : e2ee
          ? 5
          : 0,
      'session': _open ? _session : 0,
      'peer_fp': _open && (e2ee || resuming) ? peerKey : '',
      'resuming': _open && resuming,
      'ssid': wifiSsid,
      'wifi_idle': wifiIdleMinutes,
      'sas': _open && waitingSas ? '482-915' : '',
      'pod': 'Демо-радио',
      'mtu': 219,
      'tamper': 'OK',
      'bat_present': true,
      'bat_pct': 82,
      'bat_chg': false,
      'bat_low': false,
      'msgs': _open ? messages : const <Object>[],
    });
    _advance();
    return (code: 200, body: body);
  }

  /// What the second radio does between two polls.
  void _advance() {
    if (_found == 'ask') {
      _found = people.containsKey(_wanted) ? 'found' : 'none';
    }
    if (rangeState == 'asking') {
      rangeState = 'checking';
    } else if (rangeState == 'checking') {
      if (peerReachable) {
        range = _requested!;
        lastRx = _now();
      }
      rangeState = peerReachable ? 'ok' : 'failed';
      _requested = null;
    }
    if (_searching) {
      _searching = false;
      waitingSas = true;
    }
    if (_peerConfirming) {
      _peerConfirming = false;
      e2ee = true;
      _session++;
      lastRx = null;
    }
    if (resuming && peerReachable) {
      resuming = false;
      e2ee = true;
      _session++;
    }
    if (_group case final group? when group.me == 0 && peerReachable) {
      for (final member in group.members) {
        if (!member.confirmed) {
          member.confirmed = true;
          member.lastSeen = _now();
        }
      }
    }
    for (final message in messages.toList()) {
      if (message['st'] != 'tx_wait') continue;
      if (message['g'] == true) {
        final of = (message['of'] as int?) ?? 1;
        final got = (message['got'] as int?) ?? 0;
        final reachable = (groupReachableCount ?? (peerReachable ? of : 0))
            .clamp(0, of);
        final others = [
          for (final m in _group?.members ?? const <_DemoMember>[])
            if (m.index != _group?.me) m,
        ];
        if (got < reachable) {
          final nextGot = got + 1;
          message['got'] = nextGot;
          if (nextGot - 1 < others.length) {
            others[nextGot - 1].lastSeen = _now();
          }
          if (nextGot >= of) {
            message['st'] = 'tx_ack';
            final id = message['id'] as int;
            if (_repliedGroupIds.add(id) && others.isNotEmpty) {
              receiveGroup(others.first.name, 'Принято');
            }
          }
        } else if (got == 0) {
          message['st'] = 'tx_fail';
        } else {
          message['st'] = 'tx_part';
          final id = message['id'] as int;
          if (_repliedGroupIds.add(id) && others.isNotEmpty) {
            receiveGroup(others.first.name, 'Принято');
          }
        }
        continue;
      }
      message['st'] = peerReachable ? 'tx_ack' : 'tx_fail';
      if (peerReachable) receive('Принято');
    }
  }

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) async {
    _tick();
    if (!_open && path != '/api/provision' && path != '/api/pin') {
      return (code: 403, body: 'Сначала разблокируйте PIN');
    }
    switch (path) {
      case '/api/sos':
        final active = fields['active'];
        final message = fields['msg'] ?? 'SOS';
        if ((active != '1' && active != '0') ||
            utf8.encode(message).length > 96 ||
            RegExp(r'[\x00-\x1F\x7F]').hasMatch(message)) {
          return (code: 400, body: 'Неверные параметры SOS');
        }
        if (active == '1') {
          _beacon = message;
          _sent = 0;
          _nextBeacon = _now();
          _tick();
        } else {
          _nextBeacon = null;
        }
      case '/api/radio':
        if (fields.containsKey('profile')) {
          return (code: 501, body: 'Не поддерживается');
        }
        if (fields.length != 1) {
          return (code: 400, body: 'Ожидается одно поле');
        }
        if (fields['nick'] case final value?) {
          if (validateNick(value) != null) {
            return (code: 409, body: 'Ник: до 16 английских букв и цифр');
          }
          nick = value;
          return (code: 200, body: 'Ник сохранён');
        }
        if (fields['hops'] case final value?) {
          hopLimit = int.parse(value);
          return (code: 200, body: 'OK');
        }
        if (fields['relay'] case final value?) {
          relay = value == 'on';
          return (code: 200, body: 'OK');
        }
        if (fields['key_days'] case final value?) {
          final days = int.tryParse(value);
          if (days == null || days < 1 || days > 30) {
            return (code: 409, body: 'Срок смены ключей: от 1 до 30 дней.');
          }
          keyDays = days;
          return (code: 200, body: 'OK');
        }
        if (fields['callsign'] case final value?) {
          if (value.isEmpty) {
            callsign = '';
            return (code: 200, body: 'OK');
          }
          final upper = value.toUpperCase();
          final valid =
              RegExp(r'^[A-Z0-9/]{3,10}$').hasMatch(upper) &&
              RegExp(r'[A-Z]').hasMatch(upper) &&
              RegExp(r'[0-9]').hasMatch(upper);
          if (!valid) {
            return (code: 409, body: 'Неверный позывной.');
          }
          callsign = upper;
          return (code: 200, body: 'OK');
        }
        if (!e2ee || _requested != null) {
          return (code: 409, body: 'Смена дальности недоступна.');
        }
        final value = fields['range'];
        if (value != 'near' && value != 'far') {
          return (code: 400, body: 'Неверная дальность');
        }
        _requested = value;
        rangeState = 'asking';
      case '/api/provision':
        final pin1 = fields['pin1'] ?? '';
        final pin2 = fields['pin2'] ?? '';
        final valid = RegExp(r'^\d{4}$');
        if (!valid.hasMatch(pin1) || !valid.hasMatch(pin2) || pin1 == pin2) {
          return (code: 400, body: 'PIN >= 4 цифр и не равны');
        }
        _pin = pin1;
        _duress = pin2;
        vault = 'Armed';
        _authorized = true;
      case '/api/pin':
        if (_duress != null && fields['pin'] == _duress) {
          _erase();
          return (code: 200, body: 'OK');
        }
        if (fields['pin'] != _pin) {
          _failedPins++;
          if (_failedPins >= 5) {
            _erase();
            return (code: 403, body: 'Превышен лимит PIN: ключи стёрты');
          }
          return (code: 403, body: 'Неверный PIN ($_failedPins/5)');
        }
        _failedPins = 0;
        vault = 'Armed';
        _authorized = true;
      case '/api/lock':
        vault = 'Locked';
        _authorized = false;
      case '/api/pair':
        if (vault != 'Armed') {
          return (code: 409, body: 'Сначала разблокируйте PIN');
        }
        if (fields['mode'] == 'resume') {
          if (peerKey.isEmpty) {
            return (
              code: 409,
              body: 'Нет сохранённой рации: выполните сопряжение',
            );
          }
          resuming = true;
          return (code: 200, body: 'Восстанавливаю связь');
        }
        resuming = false;
        _searching = true;
      case '/api/wifi':
        final ssid = fields['ssid'] ?? '';
        final pass = fields['pass'] ?? '';
        final idle = int.tryParse(fields['idle'] ?? '');
        final netChars = RegExp(r'^[A-Za-z0-9_-]+$');
        if (ssid.isEmpty || ssid.length > 24 || !netChars.hasMatch(ssid)) {
          return (
            code: 400,
            body: 'Имя сети: до 24 латинских букв, цифр, - и _',
          );
        }
        if (pass.isNotEmpty &&
            (pass.length < 12 ||
                pass.length > 32 ||
                !netChars.hasMatch(pass))) {
          return (
            code: 400,
            body: 'Пароль: от 12 до 32 латинских букв, цифр, - и _',
          );
        }
        if (idle == null || idle < 0 || idle > 240) {
          return (code: 400, body: 'Время выключения: от 0 до 240 минут');
        }
        final restart =
            ssid != wifiSsid || (pass.isNotEmpty && pass != wifiPass);
        wifiSsid = ssid;
        if (pass.isNotEmpty) wifiPass = pass;
        wifiIdleMinutes = idle;
        return (
          code: 200,
          body: restart ? 'Сохранено. Подключитесь к сети заново' : 'Сохранено',
        );
      case '/api/sas':
        final confirm = fields['ok'] == '1';
        if (!waitingSas && (confirm || !_searching && !_peerConfirming)) {
          return (code: 409, body: 'Нет активной сверки SAS');
        }
        waitingSas = _searching = false;
        _peerConfirming = confirm;
      case '/api/group':
        return _handleGroup(fields);
      case '/api/find':
        return _handlePeople(fields);
      case '/api/send':
        if (fields.containsKey('group')) {
          if (_group == null) {
            return (code: 409, body: 'Группы нет: создайте её с телефона');
          }
          final others = _group!.members.length - 1;
          if (others <= 0) {
            return (code: 409, body: 'В группе пока никого: пригласите рацию');
          }
          if (range == 'far') {
            return (code: 409, body: 'Группа: только на обычной дальности');
          }
          if (messages.any((message) => message['st'] == 'tx_wait')) {
            return (code: 409, body: 'Ждём ACK на прошлое сообщение');
          }
          messages.add({
            'id': _nextId++,
            'st': 'tx_wait',
            'g': true,
            'got': 0,
            'of': others,
            'text': fields['msg'],
            if (callsign.isNotEmpty) 'open': true,
          });
          return (code: 202, body: 'Передано в эфир');
        }
        if (!e2ee) {
          return (code: 409, body: 'Нет E2EE сессии: сначала спарьте');
        }
        if (messages.any((message) => message['st'] == 'tx_wait')) {
          return (code: 409, body: 'Ждём ACK на прошлое сообщение');
        }
        messages.add({
          'id': _nextId++,
          'st': 'tx_wait',
          'text': fields['msg'],
          if (callsign.isNotEmpty) 'open': true,
        });
        return (code: 202, body: 'Передано в эфир');
      case '/api/zeroize':
        _erase();
        return (code: 202, body: 'Ключи уничтожаются');
    }
    return (code: 200, body: 'OK');
  }

  NodeReply _handlePeople(Map<String, String> fields) {
    switch (fields['do']) {
      case 'find':
        final number = int.tryParse(fields['no'] ?? '') ?? 0;
        if (number < 1 || number > 9999) {
          return (code: 409, body: 'Номер рации: от 1 до 9999');
        }
        if (number == 17) return (code: 409, body: 'Это номер вашей рации');
        _wanted = number;
        _found = 'ask';
      case 'call':
        if (_found != 'found') {
          return (code: 409, body: 'Сначала найдите рацию по номеру');
        }
        if (nick!.isEmpty) return (code: 409, body: 'Сначала задайте свой ник');
        _friend = {'no': _wanted, 'nick': people[_wanted]};
        _wanted = null;
        _searching = true;
      case 'accept' || 'decline':
        final from = caller;
        if (from == null) return (code: 409, body: 'Запроса нет');
        caller = null;
        if (fields['do'] == 'accept') {
          _friend = {'no': from.number, 'nick': from.nick};
          _searching = true;
        }
      case _:
        return (code: 409, body: 'Неизвестное действие');
    }
    return (code: 200, body: 'OK');
  }

  NodeReply _handleGroup(Map<String, String> fields) {
    final action = fields['do'] ?? '';
    final name = fields['name'] ?? '';
    final me = fields['me'] ?? '';
    switch (action) {
      case 'send':
        return (code: 400, body: 'Для сообщений есть /api/send');
      case 'create':
        if (_group != null) {
          return (
            code: 409,
            body: 'Рация уже в группе: сначала выйдите из неё',
          );
        }
        if (validateGroupName(name) != null || validateGroupName(me) != null) {
          return (code: 409, body: 'Имена группы и ваше: до 8 русских букв');
        }
        _group = _DemoGroup(name.trim(), 0, [_DemoMember(0, me.trim())]);
        invite = null;
        return (
          code: 200,
          body: 'Группа создана: сопрягитесь с рацией и пригласите её',
        );
      case 'invite':
        final group = _group;
        if (group == null) {
          return (code: 409, body: 'Сначала создайте группу');
        }
        if (group.me != 0) {
          return (code: 409, body: 'Приглашает только создатель группы');
        }
        if (callsign.isNotEmpty) {
          return (
            code: 409,
            body: 'Сначала выключите режим позывного: ключ нельзя передать открыто',
          );
        }
        if (!e2ee) {
          return (code: 409, body: 'Сначала сопрягитесь с этой рацией');
        }
        if (validateGroupName(name) != null) {
          return (code: 409, body: 'Имя: до 8 русских букв');
        }
        final used = {for (final m in group.members) m.index};
        int? slot;
        for (var i = 1; i < 8; i++) {
          if (!used.contains(i)) {
            slot = i;
            break;
          }
        }
        if (slot == null) {
          return (code: 409, body: 'Эта рация уже в группе, или в ней 8 раций');
        }
        group.members.add(_DemoMember(slot, name.trim(), confirmed: false));
        return (
          code: 200,
          body: 'Приглашение отправлено: подтвердите его на второй рации',
        );
      case 'remove':
        if (callsign.isNotEmpty) {
          return (
            code: 409,
            body: 'Сначала выключите режим позывного: ключ нельзя передать открыто',
          );
        }
        final group = _group;
        final target = name.length == 1 ? int.tryParse(name) : null;
        if (group == null || group.me != 0 || target == null || target < 1) {
          return (code: 409, body: 'Исключает только создатель группы');
        }
        final idx = group.members.indexWhere((m) => m.index == target);
        if (idx < 0) {
          return (code: 409, body: 'Исключает только создатель группы');
        }
        final removed = group.members.removeAt(idx);
        for (final member in group.members) {
          if (member.index != 0) member.confirmed = false;
        }
        return (
          code: 200,
          body: '${removed.name} больше не в группе, у остальных новый ключ',
        );
      case 'leave':
        if (_group == null) {
          return (code: 409, body: 'Группы нет');
        }
        _group = null;
        return (code: 200, body: 'Вы вышли из группы, ключ удалён');
      case 'accept':
      case 'decline':
        final title = invite;
        if (title == null || title.isEmpty) {
          return (code: 409, body: 'Приглашения нет');
        }
        invite = null;
        if (action == 'decline') {
          return (code: 200, body: 'Приглашение отклонено');
        }
        final members = <_DemoMember>[
          for (var i = 0; i < _inviteMembers.length && i < 7; i++)
            _DemoMember(i, _inviteMembers[i], lastSeen: _now()),
        ];
        final myIndex = members.length;
        members.add(_DemoMember(myIndex, _inviteMyName));
        _group = _DemoGroup(title, myIndex, members);
        return (code: 200, body: 'Вы в группе $title');
      default:
        return (code: 409, body: 'Неизвестное действие');
    }
  }
}
