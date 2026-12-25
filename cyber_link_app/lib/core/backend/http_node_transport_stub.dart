import 'demo_node_transport.dart';
import 'node_transport.dart';

/// A browser page from another origin cannot reach the radio, so the web
/// preview always runs on the demo radio.
NodeTransport createNodeTransport() => DemoNodeTransport();
