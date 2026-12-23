import 'user_profile_repository_contract.dart';

UserProfileRepository createUserProfileRepository() =>
    InMemoryUserProfileRepository();
