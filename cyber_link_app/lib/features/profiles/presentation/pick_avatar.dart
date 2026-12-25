import 'package:flutter/foundation.dart';
import 'package:image_picker/image_picker.dart';

Future<String?> pickAvatar() async {
  final photo = await ImagePicker().pickImage(
    source: ImageSource.gallery,
    maxWidth: 512,
    maxHeight: 512,
    imageQuality: 85,
  );
  if (photo == null) return null;
  if (!kIsWeb) return photo.path;
  // A browser blob URL expires when the page is reloaded.
  return Uri.dataFromBytes(await photo.readAsBytes()).toString();
}
