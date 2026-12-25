final _letter = RegExp(r'\p{L}', unicode: true);

/// Ignore punctuation, emoji and words that contain no letters. A nick of digits
/// shows the first of them.
String initialsFor(String name) {
  final letters = name
      .split(RegExp(r'\s+'))
      .map((word) => _letter.firstMatch(word)?.group(0))
      .whereType<String>()
      .take(2)
      .join()
      .toUpperCase();
  return letters.isEmpty
      ? RegExp(r'\d').firstMatch(name)?.group(0) ?? ''
      : letters;
}
