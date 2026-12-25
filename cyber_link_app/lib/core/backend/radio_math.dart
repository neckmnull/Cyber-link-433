import 'dart:math';

/// The radio's settings: firmware/stm32/Core/Inc/radio.h.
const double kFrequencyMhz = 433.175;

/// What encryption and the packet header add to a text, bytes.
const int kPacketOverhead = 18;

/// Weakest signal SX1268 still reads at 125 kHz, dBm (datasheet).
const Map<int, double> kSensitivity = <int, double>{
  7: -124,
  8: -127,
  9: -129.5,
  10: -132,
  11: -134.5,
  12: -137,
};

/// Time on air by Semtech AN1200.13: 125 kHz, coding rate 4/5, explicit
/// header, CRC, preamble 8.
double airtimeMs(int bytes, int sf) {
  final symbol = pow(2, sf) / 125;
  final slow = symbol > 16 ? 2 : 0;
  final blocks = ((8 * bytes - 4 * sf + 44) / (4 * (sf - slow))).ceil();
  return (20.25 + max(blocks * 5, 0)) * symbol;
}

double freeSpaceLossDb(double km) =>
    20 * log(max(km, 0.001) * kFrequencyMhz) / ln10 + 32.44;

/// Radius of the first Fresnel zone in the middle of the path, metres.
double fresnelRadius(double km) =>
    17.32 * sqrt(km / (4 * kFrequencyMhz / 1000));

/// Signal and reserve over [km] with nothing in between; [gainDb]: both
/// antennas together.
({double received, double margin}) linkBudget({
  required double km,
  required int sf,
  required double powerDbm,
  required double gainDb,
}) {
  final received = powerDbm + gainDb - freeSpaceLossDb(km);
  return (received: received, margin: received - kSensitivity[sf]!);
}
