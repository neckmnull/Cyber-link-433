enum AvatarTint {
  theme('По теме', null),
  blue('Голубой', 0xFFA9C9E6),
  purple('Лавандовый', 0xFFCFC1EC),
  green('Мятный', 0xFFA8D4BD),
  pink('Розовый', 0xFFEAC0CF),
  sand('Песочный', 0xFFE9D399),
  graphite('Графитовый', 0xFF41444D);

  const AvatarTint(this.label, this.argb);

  final String label;
  final int? argb;
}

enum AvatarShape {
  circle('Круг'),
  roundedSquare('Мягкий квадрат'),
  wave('Волнистый круг'),
  flower('Шестеренка'),
  petals('Цветок'),
  clover('Клевер'),
  sunny('Солнце'),
  diamond('Мягкий ромб'),
  pill('Капсула');

  const AvatarShape(this.label);

  final String label;
}

class AvatarStyle {
  const AvatarStyle({
    this.tint = AvatarTint.theme,
    this.shape = AvatarShape.circle,
  });

  final AvatarTint tint;
  final AvatarShape shape;

  factory AvatarStyle.fromJson(Object? source) {
    if (source is! Map) return const AvatarStyle();
    return AvatarStyle(
      tint: AvatarTint.values.firstWhere(
        (option) => option.name == source['tint'],
        orElse: () => AvatarTint.theme,
      ),
      shape: AvatarShape.values.firstWhere(
        (option) => option.name == (source['shape'] ?? source['outline']),
        orElse: () => AvatarShape.circle,
      ),
    );
  }

  Map<String, String> toJson() => {'tint': tint.name, 'shape': shape.name};
}
