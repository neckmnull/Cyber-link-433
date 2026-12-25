typedef NodeReply = ({int code, String body});

/// The radio's HTTP API. Calls throw an [Exception] when the radio cannot be
/// reached; refusals come back as a reply with a non-2xx code.
abstract interface class NodeTransport {
  bool get isDemo;
  Future<NodeReply> get(String path);
  Future<NodeReply> post(String path, Map<String, String> fields);
}
