import 'dart:math';
import 'dart:typed_data';

import 'package:flutter/services.dart';

import '../shared/models/message.dart';
import 'backend/radio_math.dart';
import 'geo.dart';

/// One place between two radios: heights in metres, the bulge of the Earth
/// included.
typedef TerrainSample = ({
  double fraction,
  double ground,
  double sight,
  double radius,
});

/// Heights around Sirius and Krasnaya Polyana from SRTM (NASA/USGS), made by
/// tools/make_terrain.py. Between the points of the grid there are 185 m to the
/// north and 134 m to the east, so houses, trees and narrow ridges are not here.
class Terrain {
  Terrain(this._heights);

  static const double south = 43.3, north = 43.8, west = 39.7, east = 40.5;
  static const int _rows = 301, _columns = 481;

  static Future<Terrain>? _loaded;
  static Future<Terrain> load() => _loaded ??= rootBundle
      .load('assets/terrain/sirius_srtm.bin')
      .then(Terrain.new);

  final ByteData _heights;

  /// Metres above the sea; null outside of the map.
  double? heightAt(double lat, double lon) {
    if (lat < south || lat > north || lon < west || lon > east) return null;
    final y = (lat - south) / (north - south) * (_rows - 1);
    final x = (lon - west) / (east - west) * (_columns - 1);
    final row = min(y.floor(), _rows - 2);
    final column = min(x.floor(), _columns - 2);
    double at(int r, int c) =>
        _heights.getInt16((r * _columns + c) * 2, Endian.little).toDouble();
    double along(int r) =>
        at(r, column) + (at(r, column + 1) - at(r, column)) * (x - column);
    return along(row) + (along(row + 1) - along(row)) * (y - row);
  }

  /// Climb along [points], metres; null when the way leaves the map.
  double? climb(List<GeoPoint> points) {
    var climb = 0.0;
    double? before;
    for (final p in points) {
      final height = heightAt(p.lat, p.lon);
      if (height == null) return null;
      if (before != null) climb += max(0, height - before);
      before = height;
    }
    return climb;
  }
}

/// What stands between two radios held [antenna] metres above the ground.
class TerrainProfile {
  TerrainProfile._(this.km, this.samples, this.clearance, this.lossDb);

  static const double antenna = 2;

  /// Null when the way leaves the map or the points are at one place.
  static TerrainProfile? between(Terrain terrain, GeoPoint from, GeoPoint to) {
    final distance = distanceMeters(from.lat, from.lon, to.lat, to.lon);
    final first = terrain.heightAt(from.lat, from.lon);
    final last = terrain.heightAt(to.lat, to.lon);
    if (first == null || last == null || distance < 50) return null;
    const wave = 299.792458 / kFrequencyMhz;
    // The air bends the wave after the ground.
    const bentEarth = 6371000 * 4 / 3;
    final steps = (distance / 100).ceil().clamp(16, 400);
    final samples = <TerrainSample>[];
    var clearance = double.infinity;
    for (var i = 0; i <= steps; i++) {
      final fraction = i / steps;
      final height =
          terrain.heightAt(
            from.lat + (to.lat - from.lat) * fraction,
            from.lon + (to.lon - from.lon) * fraction,
          ) ??
          last; // rounding at the edge of the map
      final along = distance * fraction, left = distance - along;
      final ground = height + along * left / (2 * bentEarth);
      final sight = first + antenna + (last - first) * fraction;
      final radius = sqrt(wave * along * left / distance);
      if (radius > 0) clearance = min(clearance, (sight - ground) / radius);
      samples.add((
        fraction: fraction,
        ground: ground,
        sight: sight,
        radius: radius,
      ));
    }
    // One sharp edge, ITU-R P.526.
    final v = -clearance * sqrt2;
    final loss = v <= -0.78
        ? 0.0
        : 6.9 + 20 * log(sqrt(pow(v - 0.1, 2) + 1) + v - 0.1) / ln10;
    return TerrainProfile._(distance / 1000, samples, clearance, max(0, loss));
  }

  final double km;
  final List<TerrainSample> samples;

  /// Worst free part of the first Fresnel zone: 1 is all of it, below 0 the
  /// ground is higher than the straight line.
  final double clearance;

  /// What the worst obstacle takes away.
  final double lossDb;

  bool get closed => clearance < 0;
}
