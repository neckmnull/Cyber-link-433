import 'package:flutter/material.dart';

/// The Cyber-Link radio, drawn on the same 24 dp grid as Material icons.
class DeviceIcon extends StatelessWidget {
  const DeviceIcon({super.key, this.color, this.size});

  final Color? color;
  final double? size;

  @override
  Widget build(BuildContext context) {
    final theme = IconTheme.of(context);
    final dimension = size ?? theme.size ?? 24;
    final tint =
        color ?? theme.color ?? Theme.of(context).colorScheme.onSurface;
    return CustomPaint(
      size: Size.square(dimension),
      painter: _DeviceIconPainter(
        tint.withValues(alpha: tint.a * (theme.opacity ?? 1)),
      ),
    );
  }
}

class _DeviceIconPainter extends CustomPainter {
  const _DeviceIconPainter(this.color);

  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    final stroke = Paint()
      ..color = color
      ..style = PaintingStyle.stroke
      ..strokeWidth = 2
      ..strokeCap = StrokeCap.round;

    canvas.save();
    canvas.scale(size.width / 24, size.height / 24);
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        const Rect.fromLTRB(5, 8, 19, 21),
        const Radius.circular(2),
      ),
      stroke,
    );
    canvas.drawLine(const Offset(8, 8), const Offset(8, 3), stroke);
    canvas.drawCircle(const Offset(15, 11.5), 1.5, Paint()..color = color);
    canvas.drawLine(const Offset(5, 15), const Offset(19, 15), stroke);
    for (final x in [9.0, 12.0, 15.0]) {
      canvas.drawLine(Offset(x, 17.5), Offset(x, 18.5), stroke);
    }
    canvas.restore();
  }

  @override
  bool shouldRepaint(_DeviceIconPainter oldDelegate) =>
      oldDelegate.color != color;
}
