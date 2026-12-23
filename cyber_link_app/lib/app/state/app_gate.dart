import 'package:flutter/material.dart';

import '../shell.dart';
import '../../core/backend/radio_backend.dart';
import '../../features/authentication/presentation/connection_screen.dart';
import '../../shared/widgets/ui_components.dart';
import 'app_controller.dart';

/// Switches between authentication and the authenticated shell. Also handles
/// application backgrounding for automatic locking.
class AppGate extends StatefulWidget {
  const AppGate({super.key});

  @override
  State<AppGate> createState() => _AppGateState();
}

class _AppGateState extends State<AppGate> with WidgetsBindingObserver {
  bool _initialized = false;
  bool _started = false;
  DateTime? _pausedAt;
  AppController? _controller;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final radio = AppControllerScope.of(context).radio;
    if (_started && radio.session != SessionState.active) {
      // Open chats and dialogs sit above this screen and would stay readable.
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted) Navigator.of(context).popUntil((route) => route.isFirst);
      });
    }
    if (_started) return;
    _started = true;
    _controller = AppControllerScope.of(context);
    _controller?.startTicker();
    _controller?.initialize().then((_) {
      if (mounted) setState(() => _initialized = true);
    });
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _controller?.stopTicker();
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    final controller = _controller;
    if (controller == null) return;
    if (state == AppLifecycleState.paused ||
        state == AppLifecycleState.detached) {
      _pausedAt ??= DateTime.now();
      controller.setPaused(true);
    } else if (state == AppLifecycleState.resumed && _pausedAt != null) {
      _pausedAt = null;
      controller.checkAutoLock();
      controller.setPaused(false);
      controller.radio.refresh();
    }
  }

  @override
  Widget build(BuildContext context) {
    if (!_initialized) {
      return const Scaffold(
        body: LoadingState(
          label: 'Поиск рации…',
          detail: 'Это может занять до 10 секунд.',
        ),
      );
    }
    final radio = AppControllerScope.of(context).radio;
    return radio.session == SessionState.active
        ? const AuthenticatedShell()
        : const ConnectionScreen();
  }
}
