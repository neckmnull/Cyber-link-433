import 'package:flutter/material.dart';

ImageProvider profileImageProvider(String path) {
  final data = Uri.tryParse(path)?.data;
  return data == null ? NetworkImage(path) : MemoryImage(data.contentAsBytes());
}
