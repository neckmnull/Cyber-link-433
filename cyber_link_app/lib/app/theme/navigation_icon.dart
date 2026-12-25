import 'package:flutter/material.dart';

enum NavigationSymbol { chat, compass, radio }

/// Navigation vectors from the Kotlin app's 24 dp icon set.
class NavigationIcon extends StatelessWidget {
  const NavigationIcon(this.symbol, {super.key, this.selected = false});

  final NavigationSymbol symbol;
  final bool selected;

  @override
  Widget build(BuildContext context) {
    final icon = IconTheme.of(context);
    final color = icon.color ?? Theme.of(context).colorScheme.onSurface;
    return CustomPaint(
      size: Size.square(icon.size ?? 24),
      painter: _NavigationPainter(
        symbol,
        selected,
        color.withValues(alpha: color.a * (icon.opacity ?? 1)),
      ),
    );
  }
}

class _NavigationPainter extends CustomPainter {
  const _NavigationPainter(this.symbol, this.selected, this.color);

  final NavigationSymbol symbol;
  final bool selected;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    final fill = Paint()..color = color;
    final stroke = Paint()
      ..color = color
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1.9
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;
    canvas.save();
    canvas.scale(size.width / 24, size.height / 24);
    switch ((symbol, selected)) {
      case (NavigationSymbol.chat, false):
        canvas.drawPath(
          Path()
            ..moveTo(4, 5)
            ..lineTo(20, 5)
            ..lineTo(20, 16)
            ..lineTo(9, 16)
            ..lineTo(4, 20)
            ..close()
            ..moveTo(8, 9.5)
            ..lineTo(16, 9.5)
            ..moveTo(8, 12.5)
            ..lineTo(13, 12.5),
          stroke,
        );
      case (NavigationSymbol.chat, true):
        canvas.drawPath(
          Path()
            ..moveTo(4, 4)
            ..lineTo(20, 4)
            ..arcToPoint(
              const Offset(22, 6),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(22, 16)
            ..arcToPoint(
              const Offset(20, 18),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(8.5, 18)
            ..lineTo(3.5, 21.5)
            ..lineTo(3.5, 18)
            ..arcToPoint(
              const Offset(2, 16),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(2, 6)
            ..arcToPoint(
              const Offset(4, 4),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..close(),
          fill,
        );
      case (NavigationSymbol.compass, false):
        canvas.drawPath(
          Path()
            ..moveTo(12, 3)
            ..arcToPoint(
              const Offset(12, 21),
              radius: const Radius.elliptical(9, 9),
              largeArc: true,
              clockwise: false,
            )
            ..arcToPoint(
              const Offset(12, 3),
              radius: const Radius.elliptical(9, 9),
              largeArc: true,
              clockwise: false,
            )
            ..moveTo(15.6, 8.4)
            ..lineTo(13.6, 13.6)
            ..lineTo(8.4, 15.6)
            ..lineTo(10.4, 10.4)
            ..close(),
          stroke,
        );
      case (NavigationSymbol.compass, true):
        canvas.drawPath(
          Path()
            ..fillType = PathFillType.evenOdd
            ..moveTo(12, 2)
            ..arcToPoint(
              const Offset(12, 22),
              radius: const Radius.elliptical(10, 10),
              largeArc: true,
              clockwise: false,
            )
            ..arcToPoint(
              const Offset(12, 2),
              radius: const Radius.elliptical(10, 10),
              largeArc: true,
              clockwise: false,
            )
            ..close()
            ..moveTo(16.2, 7.8)
            ..lineTo(13.8, 13.8)
            ..lineTo(7.8, 16.2)
            ..lineTo(10.2, 10.2)
            ..close(),
          fill,
        );
      case (NavigationSymbol.radio, false):
        canvas.drawPath(
          Path()
            ..moveTo(8, 3)
            ..lineTo(8, 8)
            ..moveTo(6, 8)
            ..lineTo(18, 8)
            ..arcToPoint(
              const Offset(20, 10),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(20, 19)
            ..arcToPoint(
              const Offset(18, 21),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(6, 21)
            ..arcToPoint(
              const Offset(4, 19),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..lineTo(4, 10)
            ..arcToPoint(
              const Offset(6, 8),
              radius: const Radius.elliptical(2, 2),
              largeArc: false,
              clockwise: true,
            )
            ..moveTo(8, 13)
            ..lineTo(16, 13)
            ..moveTo(8, 17)
            ..lineTo(11, 17),
          stroke,
        );
      case (NavigationSymbol.radio, true):
        canvas.drawLine(const Offset(8, 3), const Offset(8, 8), stroke);
        canvas.drawRRect(
          RRect.fromRectAndRadius(
            const Rect.fromLTRB(3.5, 7.5, 20.5, 21.5),
            const Radius.circular(2.5),
          ),
          fill,
        );
    }
    canvas.restore();
  }

  @override
  bool shouldRepaint(_NavigationPainter oldDelegate) =>
      symbol != oldDelegate.symbol ||
      selected != oldDelegate.selected ||
      color != oldDelegate.color;
}
