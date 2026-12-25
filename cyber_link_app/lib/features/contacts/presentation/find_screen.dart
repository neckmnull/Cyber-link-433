import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../../app/state/app_controller.dart';
import '../../../core/backend/radio_backend.dart';
import '../../../shared/models/node_state.dart';
import '../../../shared/widgets/ui_components.dart';

/// The number of a radio typed as a search query, or null.
String? radioNumberOf(String query) =>
    RegExp(r'^#?(\d{1,4})$').firstMatch(query.trim())?[1];

/// Looks for a radio on air by its number. Argument: a number to begin with.
class FindScreen extends StatefulWidget {
  const FindScreen({this.number, super.key});

  final String? number;

  @override
  State<FindScreen> createState() => _FindScreenState();
}

class _FindScreenState extends State<FindScreen> {
  late final _number = TextEditingController(text: widget.number);

  @override
  void initState() {
    super.initState();
    if (widget.number != null) {
      WidgetsBinding.instance.addPostFrameCallback((_) => _find());
    }
  }

  @override
  void dispose() {
    _number.dispose();
    super.dispose();
  }

  Future<void> _find() async {
    if (_number.text.isEmpty) return;
    FocusScope.of(context).unfocus();
    final error = await AppControllerScope.of(context).radio
        .findRadio(_number.text);
    if (error != null && mounted) showAppSnackBar(context, error);
  }

  Future<void> _befriend() async {
    final radio = AppControllerScope.of(context).radio;
    if (radio.node?.nick == '') {
      showAppSnackBar(
        context,
        'Сначала задайте свой ник: его увидит собеседник.',
      );
      await Navigator.of(context).pushNamed('/editOwnProfile');
      return;
    }
    final error = await radio.callFound();
    if (!mounted) return;
    if (error != null) return showAppSnackBar(context, error);
    await Navigator.of(context).pushReplacementNamed('/pair');
  }

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    if (radio.session != SessionState.active) return const Scaffold();
    final theme = Theme.of(context);
    final search = radio.node?.search;
    final person = search?.person;
    return Scaffold(
      appBar: AppBar(title: const Text('Найти по номеру')),
      body: ListView(
        padding: const EdgeInsets.all(20),
        children: [
          TextField(
            controller: _number,
            autofocus: widget.number == null,
            keyboardType: TextInputType.number,
            textInputAction: TextInputAction.search,
            inputFormatters: [
              FilteringTextInputFormatter.digitsOnly,
              LengthLimitingTextInputFormatter(4),
            ],
            onSubmitted: (_) => _find(),
            decoration: const InputDecoration(
              labelText: 'Номер рации (ID)',
              hintText: '0017',
              helperText: 'Он вверху экрана рации и в названии её Wi-Fi',
              helperMaxLines: 2,
            ),
          ),
          const SizedBox(height: 12),
          FilledButton.icon(
            style: FilledButton.styleFrom(minimumSize: const Size(48, 48)),
            onPressed: search?.step == SearchStep.asking ? null : _find,
            icon: const Icon(Icons.search),
            label: const Text('Найти'),
          ),
          const SizedBox(height: 20),
          if (search != null && person != null)
            Card(
              child: Padding(
                padding: const EdgeInsets.all(16),
                child: switch (search.step) {
                  SearchStep.asking => Row(
                    spacing: 16,
                    children: [
                      const CircularProgressIndicator(),
                      Expanded(
                        child: Text(
                          'Ищу рацию ${person.id}: рядом, потом через другие '
                          'рации. Это до 30 секунд.',
                        ),
                      ),
                    ],
                  ),
                  SearchStep.silent => Text(
                    'Рация ${person.id} не ответила. Она далеко, выключена, '
                    'закрыта PIN-кодом или у неё нет ника.',
                  ),
                  SearchStep.found => Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    spacing: 12,
                    children: [
                      Row(
                        spacing: 12,
                        children: [
                          Avatar(initials: initialsOf(person.nick), size: 56),
                          Expanded(
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Text(
                                  person.nick,
                                  style: theme.textTheme.titleLarge,
                                ),
                                Text(
                                  'ID ${person.id} · ${search.hops == 0 ? 'напрямую' : 'через ${search.hops}'}',
                                ),
                              ],
                            ),
                          ),
                        ],
                      ),
                      const Text(
                        'Назваться можно кем угодно, поэтому потом сверьте код '
                        'из шести цифр. Личный чат перейдёт к этой рации.',
                      ),
                      FilledButton(
                        style: FilledButton.styleFrom(
                          minimumSize: const Size(48, 48),
                        ),
                        onPressed: _befriend,
                        child: const Text('Связать'),
                      ),
                    ],
                  ),
                },
              ),
            ),
        ],
      ),
    );
  }
}

/// Somebody has found this radio by its number and wants to pair.
class FriendRequestCard extends StatelessWidget {
  const FriendRequestCard(this.caller, {super.key});

  final Person caller;

  @override
  Widget build(BuildContext context) {
    final radio = AppControllerScope.of(context).radio;
    final theme = Theme.of(context);
    final ink = theme.colorScheme.onSecondaryContainer;
    Future<void> answer({required bool accept}) async {
      final error = await radio.answerCall(accept: accept);
      if (!context.mounted) return;
      if (error != null) return showAppSnackBar(context, error);
      if (accept) await Navigator.of(context).pushNamed('/pair');
    }

    return Card(
      color: theme.colorScheme.secondaryContainer,
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          spacing: 8,
          children: [
            Text(
              '${caller.nick} хочет связаться',
              style: theme.textTheme.titleMedium?.copyWith(color: ink),
            ),
            Text(
              '${caller.id.isEmpty ? 'Рация без номера' : 'ID ${caller.id}'}. '
              'После согласия сверьте с собеседником код из шести цифр. Личный чат '
              'перейдёт к этой рации.',
              style: theme.textTheme.bodyMedium?.copyWith(color: ink),
            ),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                FilledButton(
                  style: FilledButton.styleFrom(
                    minimumSize: const Size(48, 48),
                  ),
                  onPressed: () => answer(accept: true),
                  child: const Text('Принять'),
                ),
                OutlinedButton(
                  style: OutlinedButton.styleFrom(
                    minimumSize: const Size(48, 48),
                  ),
                  onPressed: () => answer(accept: false),
                  child: const Text('Отклонить'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
