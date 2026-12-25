import 'package:flutter/material.dart';

import 'wallpaper_image_stub.dart'
    if (dart.library.io) 'wallpaper_image_io.dart'
    if (dart.library.html) 'wallpaper_image_web.dart'
    as platform;

Widget buildWallpaperImage(String path, Color fallback) =>
    platform.buildWallpaperImage(path, fallback);
