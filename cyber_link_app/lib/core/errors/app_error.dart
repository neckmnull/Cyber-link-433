/// Every user-facing error answers three questions: what happened, whether
/// user data is affected, and what the user can do next.
class UserFacingError {
  const UserFacingError({
    required this.title,
    required this.detail,
    required this.nextStep,
  });

  final String title;
  final String detail;
  final String nextStep;

  @override
  String toString() => '$title. $detail $nextStep';
}

const UserFacingError kActionFailedError = UserFacingError(
  title: 'Не удалось выполнить действие',
  detail: 'Прежние данные не изменены.',
  nextStep: 'Повторите попытку.',
);
