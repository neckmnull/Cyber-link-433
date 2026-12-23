import 'dart:async';

import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';

import '../../core/backend/radio_backend.dart';
import '../../core/backend/wire_codec.dart';
import '../../core/errors/app_error.dart';
import '../../core/location.dart';
import '../../core/storage/app_settings.dart';
import '../../core/storage/settings_repository.dart';
import '../../core/storage/user_profile_repository.dart';
import '../../shared/models/message.dart';
import '../../shared/models/trust.dart';
import '../../shared/models/user_profile.dart';

/// Joins the radio, the local settings and the local profile for the UI.
/// Radio state and commands are reached through [radio].
class AppController extends ChangeNotifier {
  AppController({
    required this.radio,
    this.background,
    this.locate = currentPosition,
    SettingsRepository? settingsRepository,
    UserProfileRepository? userProfileRepository,
  }) : _settingsRepository = settingsRepository ?? InMemorySettingsRepository(),
       _userProfileRepository =
           userProfileRepository ?? InMemoryUserProfileRepository() {
    radio.addListener(_onRadio);
    radio.onVerified = setVerifiedKey;
    radio.onIncoming = _notifyIncoming;
    background?.setMethodCallHandler((call) async {
      if (call.method != 'poll' || !_running) return false;
      checkAutoLock();
      if (_paused && _running) await radio.refresh();
      _syncService();
      return _running && radio.online;
    });
  }

  final MethodChannel? background;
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

  void _notifyIncoming() {
    if (_paused && _running && radio.session != SessionState.closed) {
      unawaited(_native('message'));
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

  /// Null takes the "verified" mark back.
  Future<void> setVerifiedKey(String? key) =>
      updateSettings(_settings.copyWith(verifiedKey: () => key));

  final List<FieldMark> _marks = <FieldMark>[];
  List<FieldMark> get marks => List.unmodifiable(_marks);

  void _onRadio() {
    _syncService();
    if (radio.online &&
        radio.session == SessionState.active &&
        sosActive == _pendingSosState) {
      _pendingSosState = null;
      sosError = null;
    }
    // Marks are places the user has been: they go with the conversation.
    if (radio.session == SessionState.closed) _marks.clear();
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
    stopTicker();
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
  Future<String?> sendLocation() async {
    final epoch = radio.epoch;
    try {
      final point = await locate();
      if (radio.epoch != epoch) return 'Сеанс завершён, место не отправлено.';
      radio.send(encodeGeo(point));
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

  Future<void> setDefaultWallpaper(ChatWallpaper wallpaper) async {
    await updateSettings(_settings.copyWith(defaultWallpaper: wallpaper));
  }

  Future<void> setConversationWallpaper(
    String conversationId,
    ChatWallpaper wallpaper,
  ) async {
    final wallpapers = Map<String, ChatWallpaper>.from(
      _settings.conversationWallpapers,
    )..[conversationId] = wallpaper;
    await updateSettings(
      _settings.copyWith(conversationWallpapers: wallpapers),
    );
  }

  Future<void> resetConversationWallpaper(String conversationId) async {
    final wallpapers = Map<String, ChatWallpaper>.from(
      _settings.conversationWallpapers,
    )..remove(conversationId);
    await updateSettings(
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
