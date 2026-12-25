import 'dart:async';

import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';

import '../../core/backend/demo_node_transport.dart';
import '../../core/backend/field_codec.dart';
import '../../core/backend/radio_backend.dart';
import '../../core/backend/route_codec.dart';
import '../../core/backend/wire_codec.dart';
import '../../core/errors/app_error.dart';
import '../../core/location.dart';
import '../../core/phone.dart';
import '../../core/storage/app_settings.dart';
import '../../core/storage/settings_repository.dart';
import '../../core/storage/user_profile_repository.dart';
import '../../shared/models/avatar_style.dart';
import '../../shared/models/message.dart';
import '../../shared/models/trust.dart';
import '../../shared/models/user_profile.dart';
import '../../shared/widgets/ui_components.dart';

/// Where somebody was when their position came over the radio.
typedef KnownPlace = ({
  String name,
  GeoPoint point,
  DateTime time,
  bool old,
  bool sos,
});

/// Joins the radio, the local settings and the local profile for the UI.
/// Radio state and commands are reached through [radio].
class AppController extends ChangeNotifier {
  AppController({
    required this.radio,
    this.background,
    this.locate = currentPosition,
    this.stand,
    SettingsRepository? settingsRepository,
    UserProfileRepository? userProfileRepository,
  }) : _settingsRepository = settingsRepository ?? InMemorySettingsRepository(),
       _userProfileRepository =
           userProfileRepository ?? InMemoryUserProfileRepository(),
       _lastRadioEpoch = radio.epoch {
    radio.addListener(_onRadio);
    radio.onVerified = setVerifiedKey;
    radio.onIncoming = _notifyIncoming;
    radio.onGroupIncoming = _notifyGroupIncoming;
    radio.onSosIncoming = _notifySosIncoming;
    background?.setMethodCallHandler((call) async {
      if (call.method != 'poll' || !_running) return false;
      checkAutoLock();
      if (_paused && _running) await radio.refresh();
      _syncService();
      return _running && radio.online;
    });
  }

  final MethodChannel? background;

  /// The pretend radio of the demo: the user can play the second side.
  final DemoNodeTransport? stand;
  bool _running = false;
  bool _paused = false;
  bool _disposed = false;

  Future<bool> _native(String method) async {
    try {
      return await background?.invokeMethod<bool>(method) ?? false;
    } on Exception {
      return false;
    }
  }

  Future<bool> setNotifications(bool enabled) async {
    if (enabled && !await _native('permission')) return false;
    return updateSettings(_settings.copyWith(notifications: enabled));
  }

  bool _autoSpeak = false;

  /// Reads incoming messages aloud while the app is open.
  bool get autoSpeak => _autoSpeak;

  set autoSpeak(bool on) {
    _autoSpeak = on;
    if (!on) unawaited(stopSpeaking());
    notifyListeners();
  }

  void _speakLast() {
    if (!_autoSpeak || _paused || radio.session != SessionState.active) return;
    final message = radio.allMessages.last;
    speak('${message.who ?? ''} ${message.preview}').catchError((Object _) {
      autoSpeak = false; // no Russian voice: the switch shows it
    });
  }

  void _notifyIncoming() {
    _speakLast();
    if (_paused && _running && radio.session != SessionState.closed) {
      unawaited(_native('message'));
    }
  }

  void _notifyGroupIncoming() {
    _speakLast();
    if (_paused && _running && radio.session != SessionState.closed) {
      unawaited(_native('group_message'));
    }
  }

  void _notifySosIncoming() {
    if (_paused && _running && radio.session != SessionState.closed) {
      unawaited(_native('sos'));
    }
  }

  void _syncService() {
    if (background == null || _disposed) return;
    final lost =
        !radio.online &&
        (radio.lastPoll == null ||
            DateTime.now().difference(radio.lastPoll!) >=
                const Duration(minutes: 2));
    final wanted =
        _settings.notifications &&
        radio.session != SessionState.closed && // a locked app still listens
        !lost;
    if (_running && !wanted) {
      _running = false;
      unawaited(_native('stop'));
    } else if (wanted && !_running && !_paused && radio.online) {
      _running = true;
      _native('start').then((ok) {
        if (!ok && !_disposed && _running) {
          _running = false;
          updateSettings(_settings.copyWith(notifications: false));
        }
      });
    }
  }

  void setPaused(bool paused) {
    _paused = paused;
    if (paused && _settings.autoLock == AutoLock.immediately) radio.lock();
    if (!paused && _running) {
      // Android may have stopped the service while the app was away.
      _running = false;
      if (radio.session == SessionState.closed || !radio.online) {
        unawaited(_native('stop'));
      }
    }
    _syncService();
  }

  final RadioBackend radio;
  final Future<GeoPoint> Function() locate;
  final SettingsRepository _settingsRepository;
  final UserProfileRepository _userProfileRepository;

  AppSettings _settings = const AppSettings();
  UserProfile? _profile;
  UserFacingError? _error;
  DateTime _lastInteraction = DateTime.now();
  Timer? _ticker;
  bool _sosBusy = false;
  bool get sosBusy => _sosBusy;
  String? sosError;
  bool? _pendingSosState;

  AppSettings get settings => _settings;
  UserFacingError? get error => _error;
  UserProfile get profile => _profile ?? UserProfile.demo();
  bool get sosActive => radio.node?.sos == true;
  PeerTrust get peerTrust => peerTrustOf(radio.node, _settings.verifiedKey);

  bool _promptPeerName = false;
  bool get shouldPromptPeerName =>
      _promptPeerName && _friendNick == null; // a name has come over the radio

  String? get _friendNick => switch (radio.node?.friend?.nick) {
    final String nick when nick.isNotEmpty => nick,
    _ => null,
  };

  /// As in a phone book: the name given here, else the nick of the friend.
  String get peerName => _settings.peerName != AppSettings.nobody
      ? _settings.peerName
      : _friendNick ?? AppSettings.nobody;

  /// The nick in the radio, which can be changed there too, else the local one.
  String get myName => switch (radio.node?.nick) {
    final String nick when nick.isNotEmpty => nick,
    _ => profile.nickname,
  };

  bool consumePeerNamePrompt() {
    if (!_promptPeerName) return false;
    _promptPeerName = false;
    notifyListeners();
    return true;
  }

  /// Null takes the "verified" mark back.
  Future<void> setVerifiedKey(String? key) async {
    final changedPeer =
        key != null &&
        _settings.verifiedKey != null &&
        _settings.verifiedKey != key;
    final saved = await updateSettings(
      _settings.copyWith(
        verifiedKey: () => key,
        peerName: changedPeer ? AppSettings.nobody : null,
      ),
    );
    if (saved && changedPeer) {
      _promptPeerName = true;
      notifyListeners();
    }
  }

  final List<FieldMark> _marks = <FieldMark>[];
  List<FieldMark> get marks => List.unmodifiable(_marks);

  final List<GeoPoint> _route = <GeoPoint>[];

  /// The way drawn on the map.
  List<GeoPoint> get route => List.unmodifiable(_route);

  final Compass compass = Compass();
  GeoPoint? _here;

  /// Where the phone was when it was asked last.
  GeoPoint? get here => _here;

  /// Returns an explanation when the position is unknown.
  Future<String?> findMe() async {
    final epoch = radio.epoch;
    try {
      final point = await locate();
      if (epoch != radio.epoch) return 'Сеанс завершён.';
      _here = point;
      notifyListeners();
      unawaited(compass.correctFor(point));
      return null;
    } on LocationUnavailable catch (error) {
      return error.reason;
    }
  }

  /// The last position of everybody who has sent one, the newest first.
  List<KnownPlace> get places {
    final last = <String, KnownPlace>{};
    for (final m in radio.allMessages) {
      final point = m.geo;
      if (!m.incoming || point == null) continue;
      final name = m.who ?? (m.group ? 'Участник группы' : peerName);
      last.remove(name);
      last[name] = (
        name: name,
        point: point,
        time: m.createdAt,
        old: m.old,
        sos: false,
      );
    }
    return [
      ...last.values.toList().reversed,
      // Not encrypted: nobody knows who has really sent it.
      if (radio.alerts.firstOrNull case final alert?)
        if (parseWire(alert).geo case final point?)
          (
            name: 'SOS, не проверен',
            point: point,
            time: DateTime.now(),
            old: true,
            sos: true,
          ),
    ];
  }

  void placeMark(String kind, double lat, double lon, String caption) {
    _marks.add(FieldMark(kind, lat, lon, 0, DateTime.now(), caption: caption));
    if (_marks.length > 50) _marks.removeAt(0);
    notifyListeners();
  }

  void extendRoute(GeoPoint point) {
    if (_route.length == 200) return;
    _route.add(point);
    notifyListeners();
  }

  void shortenRoute() {
    _route.removeLast();
    notifyListeners();
  }

  void clearMap() {
    _marks.clear();
    _route.clear();
    notifyListeners();
  }

  void openRoute(FieldRoute received) {
    _marks
      ..clear()
      ..addAll(received.marks);
    _route
      ..clear()
      ..addAll(received.points);
    notifyListeners();
  }

  /// The texts that carry the map to the second phone. Throws
  /// [FormatException] with an explanation.
  List<String> routeTexts() => encodeRoute(
    FieldRoute(points: _route, marks: _marks),
    transfer: (DateTime.now().millisecondsSinceEpoch % 60466176).toRadixString(
      36,
    ),
    budget: radio.textLimit,
  );

  /// The messages with the points of the route that [note] announces.
  List<ChatMessage> routeParts(ChatMessage note) => switch (note.field) {
    RouteNote(:final id) => [
      for (final m in radio.messagesFor(group: note.group))
        if (m.incoming == note.incoming && m.who == note.who)
          if (m.field case final RoutePart part when part.id == id) m,
    ],
    _ => const [],
  };

  final Set<String> _starredIds = <String>{};
  DateTime? _peerLastHeardAt;
  int? _peerLastRxAge;
  int _lastRadioEpoch;
  int _sessionViewEpoch = 0;

  /// Increments whenever the session locks, closes or wipes so UI search boxes
  /// and transient filters drop their contents immediately.
  int get sessionViewEpoch => _sessionViewEpoch;

  bool starred(ChatMessage message) =>
      radio.session == SessionState.active && _starredIds.contains(message.id);

  List<ChatMessage> get starredMessages => radio.session != SessionState.active
      ? const <ChatMessage>[]
      : [
          for (final m in radio.allMessages)
            if (_starredIds.contains(m.id)) m,
        ];

  void toggleStar(ChatMessage message) {
    if (radio.session != SessionState.active) return;
    if (!_starredIds.remove(message.id)) {
      _starredIds.add(message.id);
    }
    notifyListeners();
  }

  void deleteMessage(String id) {
    _starredIds.remove(id);
    final message = radio.allMessages.where((m) => m.id == id).firstOrNull;
    if (message?.field is RouteNote) {
      for (final part in routeParts(message!)) {
        radio.delete(part.id);
      }
    }
    radio.delete(id);
  }

  void clearChatHistory() {
    _starredIds.clear();
    radio.clearHistory();
  }

  /// Confirmed last-heard timestamp of the paired radio; null outside active session.
  DateTime? get peerLastHeardAt =>
      radio.session == SessionState.active ? _peerLastHeardAt : null;

  String get peerLastContactLabel {
    if (radio.session != SessionState.active) return 'нет данных';
    final node = radio.node;
    if (!radio.online || node == null || !node.e2ee) return 'нет данных';
    final heardAt = _peerLastHeardAt;
    final age = _peerLastRxAge;
    if (heardAt == null || age == null) return 'Ещё не слышали';
    final time = clockTime(heardAt.toLocal());
    if (age < 120) return 'На связи · $time';
    if (age < 3600) return 'Слышали ${age ~/ 60} мин назад · $time';
    return 'Слышали ${age ~/ 3600} ч ${(age % 3600) ~/ 60} мин назад · $time';
  }

  void _onRadio() {
    _syncService();
    if (radio.online &&
        radio.session == SessionState.active &&
        sosActive == _pendingSosState) {
      _pendingSosState = null;
      sosError = null;
    }
    final epochChanged = radio.epoch != _lastRadioEpoch;
    // Favorites survive local app lock; clear only on session close or wipe.
    if (radio.session == SessionState.closed || epochChanged) {
      _lastRadioEpoch = radio.epoch;
      _starredIds.clear();
    }
    // Marks are places the user has been: they go with the conversation.
    if (radio.session == SessionState.closed) {
      _marks.clear();
      _route.clear();
      _here = null;
      compass.forgetPlace();
      _promptPeerName = false;
    }
    if (radio.session != SessionState.active || epochChanged) {
      if (_autoSpeak) {
        _autoSpeak = false;
        unawaited(stopSpeaking());
      }
      _peerLastHeardAt = null;
      _peerLastRxAge = null;
      _sessionViewEpoch++;
    }
    if (radio.session == SessionState.active) {
      final liveIds = {for (final m in radio.allMessages) m.id};
      _starredIds.retainAll(liveIds);
      final age = radio.online && radio.node?.e2ee == true
          ? radio.node?.lastRxSeconds
          : null;
      if (age == null) {
        _peerLastRxAge = null;
        _peerLastHeardAt = null;
      } else {
        _peerLastRxAge = age;
        _peerLastHeardAt = (radio.lastPoll ?? DateTime.now()).subtract(
          Duration(seconds: age),
        );
      }
    }
    notifyListeners();
  }

  /// Marks the phone's position. Returns an explanation when it is unknown.
  Future<String?> addMark(String kind) async {
    try {
      final p = await locate();
      _marks.add(
        FieldMark(kind, p.lat, p.lon, p.accuracyMeters, DateTime.now()),
      );
      if (_marks.length > 50) _marks.removeAt(0);
      notifyListeners();
      return null;
    } on LocationUnavailable catch (error) {
      return error.reason;
    }
  }

  void removeMark(FieldMark mark) {
    _marks.remove(mark);
    notifyListeners();
  }

  Future<void> initialize() async {
    try {
      _settings = await _settingsRepository.load();
    } on Object {
      _settings = const AppSettings();
      _error = const UserFacingError(
        title: 'Не удалось загрузить настройки',
        detail: 'Используются настройки по умолчанию.',
        nextStep: 'Проверьте свободное место и перезапустите приложение.',
      );
    }
    try {
      _profile = await _userProfileRepository.load();
    } on Object {
      _profile = UserProfile.demo();
    }
    await radio.refresh();
    notifyListeners();
  }

  /// Updates the local profile and persists it. Returns false when the
  /// change was rejected.
  Future<bool> updateProfile({
    required String nickname,
    String? username,
    String? bio,
    String? avatarPath,
    bool clearAvatar = false,
    ProfileVisibility? visibility,
  }) async {
    final current = profile;
    if (nickname.trim().isEmpty) {
      _setError(
        const UserFacingError(
          title: 'Некорректные данные',
          detail: 'Ник не может быть пустым.',
          nextStep: 'Введите ник и попробуйте снова.',
        ),
      );
      return false;
    }
    final nextBio = bio ?? current.bio;
    final nextUsername = username ?? current.username;
    final updated = current.copyWith(
      nickname: nickname.trim(),
      username: nextUsername,
      bio: nextBio,
      avatarPath: clearAvatar ? null : (avatarPath ?? current.avatarPath),
      visibility: visibility ?? current.visibility,
    );
    try {
      await _userProfileRepository.save(updated);
      _profile = updated;
      notifyListeners();
      return true;
    } on Object {
      _setError(kActionFailedError);
      return false;
    }
  }

  /// Polls the radio and watches the auto-lock once a second. The timer is
  /// owned by the app gate so that it stops with the widget tree.
  void startTicker() {
    _ticker ??= Timer.periodic(const Duration(seconds: 1), (_) {
      checkAutoLock();
      if (!_paused) radio.refresh();
      _syncService();
    });
  }

  void stopTicker() {
    _ticker?.cancel();
    _ticker = null;
  }

  @override
  void dispose() {
    _disposed = true;
    background?.setMethodCallHandler(null);
    if (_running) unawaited(_native('stop'));
    radio.onIncoming = null;
    radio.onGroupIncoming = null;
    radio.onSosIncoming = null;
    stopTicker();
    compass.dispose();
    radio.removeListener(_onRadio);
    super.dispose();
  }

  void noteInteraction() {
    _lastInteraction = DateTime.now();
  }

  void checkAutoLock() {
    final duration = _settings.autoLock.duration;
    // "Immediately" means when the app leaves foreground (handled by AppGate),
    // not locking a freshly opened session on the next timer tick.
    if (duration == null || duration == Duration.zero) return;
    if (DateTime.now().difference(_lastInteraction) >= duration) radio.lock();
  }

  /// Sends the phone's position. Returns an explanation when it is unknown.
  Future<String?> sendLocation({bool group = false}) async {
    final epoch = radio.epoch;
    try {
      final point = await locate();
      if (radio.epoch != epoch) return 'Сеанс завершён, место не отправлено.';
      radio.send(encodeGeo(point), group: group);
      return null;
    } on LocationUnavailable catch (error) {
      return error.reason;
    }
  }

  Future<void> startSos() => _changeSos(true);
  Future<void> stopSos() => _changeSos(false);

  void dismissSosError() {
    sosError = null;
    notifyListeners();
  }

  Future<void> _changeSos(bool start) async {
    if (_sosBusy || sosActive == start) return;
    _sosBusy = true;
    _pendingSosState = null;
    sosError = null;
    notifyListeners();
    try {
      var message = 'SOS! Нужна помощь';
      if (start && radio.online) {
        // Never wait for a slow GPS fix or repeat the command to add a fix.
        try {
          final point = await locate().timeout(const Duration(seconds: 3));
          if (point.lat.abs() <= 90 && point.lon.abs() <= 180) {
            message += ' ${encodeGeo(point)}';
          }
        } on Exception {
          // The beacon must work without location permission.
        }
      }
      final error = await radio.setSos(start, message: message);
      if (error != null) {
        _pendingSosState = start;
        sosError = start
            ? 'SOS НЕ ЗАПУЩЕН — нет подтверждения запуска. $error Проверьте рацию.'
            : 'Остановка SOS не подтверждена. $error Проверьте рацию.';
      }
    } finally {
      _sosBusy = false;
      if (!_disposed) notifyListeners();
    }
  }

  Future<bool> updateSettings(AppSettings value) async {
    try {
      await _settingsRepository.save(value);
      _settings = value;
      _syncService();
      _error = null;
      notifyListeners();
      return true;
    } on Object {
      _setError(
        const UserFacingError(
          title: 'Не удалось сохранить настройку',
          detail: 'Предыдущее значение осталось без изменений.',
          nextStep: 'Проверьте свободное место и повторите попытку.',
        ),
      );
      return false;
    }
  }

  Future<bool> setAvatarStyle(String key, AvatarStyle style) => updateSettings(
    _settings.copyWith(
      avatarStyles: Map.unmodifiable({..._settings.avatarStyles, key: style}),
    ),
  );

  Future<bool> setDefaultWallpaper(ChatWallpaper wallpaper) {
    return updateSettings(_settings.copyWith(defaultWallpaper: wallpaper));
  }

  Future<bool> setConversationWallpaper(
    String conversationId,
    ChatWallpaper wallpaper,
  ) {
    final wallpapers = Map<String, ChatWallpaper>.from(
      _settings.conversationWallpapers,
    )..[conversationId] = wallpaper;
    return updateSettings(
      _settings.copyWith(conversationWallpapers: wallpapers),
    );
  }

  Future<bool> resetConversationWallpaper(String conversationId) {
    final wallpapers = Map<String, ChatWallpaper>.from(
      _settings.conversationWallpapers,
    )..remove(conversationId);
    return updateSettings(
      _settings.copyWith(conversationWallpapers: wallpapers),
    );
  }

  Future<void> recordRecentEmoji(String emoji) async {
    final recent = <String>[
      emoji,
      ..._settings.recentEmojis.where((value) => value != emoji),
    ].take(24).toList();
    await updateSettings(_settings.copyWith(recentEmojis: recent));
  }

  Future<ChatWallpaper> saveWallpaperPhoto(List<int> bytes) async {
    final path = await _settingsRepository.saveWallpaperPhoto(bytes);
    return ChatWallpaper(
      id: 'photo-${DateTime.now().microsecondsSinceEpoch}',
      kind: WallpaperKind.photo,
      photoPath: path,
      colors: const <int>[0xFF66527A],
    );
  }

  void _setError(UserFacingError value) {
    _error = value;
    notifyListeners();
  }
}

/// Scope used by all feature widgets. Kept from the existing project's
/// convention (InheritedNotifier) so no extra state-management dependency is
/// required.
class AppControllerScope extends InheritedNotifier<AppController> {
  const AppControllerScope({
    super.key,
    required AppController controller,
    required super.child,
  }) : super(notifier: controller);

  static AppController of(BuildContext context) {
    final scope = context
        .dependOnInheritedWidgetOfExactType<AppControllerScope>();
    assert(scope != null, 'AppControllerScope is missing above this widget');
    return scope!.notifier!;
  }
}
