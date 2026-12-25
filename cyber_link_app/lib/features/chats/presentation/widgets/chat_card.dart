import 'package:flutter/material.dart';

/// One conversation in the chat list: the paired radio or the group.
class ChatCard extends StatelessWidget {
  const ChatCard({
    super.key,
    required this.leading,
    required this.title,
    required this.preview,
    this.footer = const <Widget>[],
    this.unread = 0,
    required this.onTap,
    this.onLongPress,
  });

  final Widget leading;
  final String title;
  final String preview;

  /// Status, time and marks under the preview.
  final List<Widget> footer;
  final int unread;
  final VoidCallback onTap;
  final VoidCallback? onLongPress;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final colors = theme.colorScheme;
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
      child: Material(
        color: colors.surfaceContainerLow,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(20),
          side: BorderSide(
            color: colors.outlineVariant.withValues(alpha: 0.25),
          ),
        ),
        clipBehavior: Clip.antiAlias,
        child: ListTile(
          minTileHeight: 78,
          leading: leading,
          title: Text(
            title,
            style: theme.textTheme.titleMedium?.copyWith(
              fontWeight: FontWeight.w700,
            ),
          ),
          subtitle: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              const SizedBox(height: 2),
              Text(preview, maxLines: 1, overflow: TextOverflow.ellipsis),
              if (footer.isNotEmpty) ...[
                const SizedBox(height: 4),
                Wrap(
                  spacing: 8,
                  runSpacing: 4,
                  crossAxisAlignment: WrapCrossAlignment.center,
                  children: footer,
                ),
              ],
            ],
          ),
          trailing: unread > 0 ? Badge(label: Text('$unread')) : null,
          onTap: onTap,
          onLongPress: onLongPress,
        ),
      ),
    );
  }
}
