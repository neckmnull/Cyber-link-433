import 'dart:io';

import 'package:flutter/material.dart';

ImageProvider profileImageProvider(String path) => FileImage(File(path));
