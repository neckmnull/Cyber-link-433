import 'package:flutter/material.dart';

import '../../../app/shell.dart';
import '../../../app/state/app_controller.dart';
import '../../../shared/widgets/ui_components.dart';

class SettingsScreen extends StatelessWidget {
  const SettingsScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final controller = AppControllerScope.of(context);
    return Scaffold(
      backgroundColor: Colors.transparent,
      appBar: const MainAppBar(title: 'Настройки'),
      body: ListView(
        padding: const EdgeInsets.only(bottom: 24),
        children: [
          SettingsGroup(
            rows: [
              SettingsSwitch(
                title: 'Расширенные настройки',
                subtitle: 'Радиолаборатория, профиль рельефа, поиск по сигналу',
                value: controller.settings.advanced,
                onChanged: (on) => controller.updateSettings(
                  controller.settings.copyWith(advanced: on),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          SettingsGroup(
            rows: [
              SettingsTile(
                icon: Icons.person_outline,
                title: 'Мой профиль',
                subtitle: 'Ник, имя пользователя, биография, аватар',
                onTap: () => Navigator.of(context).pushNamed('/ownProfile'),
              ),
              SettingsTile(
                icon: Icons.people_outline,
                title: 'Собеседник и ключ',
                subtitle: 'Проверка ключа и имя собеседника',
                onTap: () => Navigator.of(context).pushNamed('/contacts'),
              ),
              SettingsTile(
                icon: Icons.palette_outlined,
                title: 'Оформление',
                subtitle: 'Тема, палитры, шрифт, фон чата, размер текста',
                onTap: () => Navigator.of(context).pushNamed('/appearance'),
              ),
              if (controller.background != null)
                SettingsSwitch(
                  title: 'Уведомления в фоне',
                  subtitle: 'Новые сообщения и открытые SOS без текста. Работают и при блокировке приложения.',
                  value: controller.settings.notifications,
                  onChanged: (enabled) async {
                    if (enabled &&
                        !await showConfirmation(
                          context,
                          title: 'Разрешить уведомления?',
                          message: 'Для приёма при выключенном экране Android покажет постоянное уведомление об опросе рации. Это расходует заряд. При сообщении появится только «Новое сообщение», при SOS — «Получен сигнал SOS» без текста. Опрос остановится при завершении сеанса, блокировке рации или через две минуты без связи.',
                          confirmLabel: 'Продолжить',
                        )) {
                      return;
                    }
                    if (!context.mounted) return;
                    final ok = await controller.setNotifications(enabled);
                    if (!ok && context.mounted) {
                      showAppSnackBar(
                        context,
                        'Проверьте разрешение уведомлений в настройках Android.',
                      );
                    }
                  },
                ),
              SettingsTile(
                icon: Icons.shield_outlined,
                title: 'Безопасность',
                subtitle: 'Автоблокировка, удаление переписки',
                onTap: () => Navigator.of(context).pushNamed('/security'),
              ),
              SettingsTile(
                icon: Icons.accessibility_new_outlined,
                title: 'Доступность',
                subtitle: 'Масштаб текста, контраст, крупные элементы',
                onTap: () => Navigator.of(context).pushNamed('/accessibility'),
              ),
              SettingsTile(
                icon: Icons.info_outlined,
                title: 'О приложении',
                subtitle: 'Назначение и ограничения',
                onTap: () => Navigator.of(context).pushNamed('/about'),
              ),
            ],
          ),
          const SizedBox(height: 16),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: OutlinedButton.icon(
              icon: const Icon(Icons.logout_outlined),
              onPressed: () async {
                final confirmed = await showConfirmation(
                  context,
                  title: 'Завершить сеанс?',
                  message:
                      'Переписка и неотправленные сообщения удалятся из телефона. '
                      'Метки тоже исчезнут. Рация останется разблокированной. Активный SOS продолжится.',
                  confirmLabel: 'Завершить сеанс',
                );
                if (!confirmed) return;
                controller.radio.logout();
              },
              label: const Text('Завершить сеанс'),
            ),
          ),
        ],
      ),
    );
  }
}
