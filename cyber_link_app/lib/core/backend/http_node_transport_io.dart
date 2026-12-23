import 'dart:convert';
import 'dart:io';

import 'package:flutter/services.dart';

import 'node_transport.dart';

NodeTransport createNodeTransport() => Platform.isAndroid
    ? HttpNodeTransport.android(const MethodChannel('cyberlink/http'))
    : HttpNodeTransport();

class HttpNodeTransport implements NodeTransport {
  HttpNodeTransport([String baseUrl = 'http://192.168.4.1'])
    : _base = Uri.parse(baseUrl),
      _channel = null;

  HttpNodeTransport.android(this._channel)
    : _base = Uri.parse('http://192.168.4.1');

  final MethodChannel? _channel;

  final Uri _base;
  final HttpClient _client = HttpClient()
    ..connectionTimeout = const Duration(seconds: 4);

  /// The radio gives it for a right PIN; without it the radio looks locked.
  Cookie? _session;

  @override
  bool get isDemo => false;

  @override
  Future<NodeReply> get(String path) => _exchange('GET', path, null);

  @override
  Future<NodeReply> post(String path, Map<String, String> fields) => _exchange(
    'POST',
    path,
    fields.isEmpty
        ? const <int>[]
        : utf8.encode(Uri(queryParameters: fields).query),
  );

  Future<NodeReply> _exchange(String method, String path, List<int>? form) {
    Future<NodeReply> run() async {
      if (_channel case final channel?) {
        final response = await channel.invokeMapMethod<String, dynamic>(
          'request',
          {
            'path': path,
            'form': form == null ? null : utf8.decode(form),
            'cookie': _session == null ? null : 'sid=${_session!.value}',
          },
        );
        if (response?['cookie'] case final String header) {
          final cookie = Cookie.fromSetCookieValue(header);
          if (cookie.name == 'sid') _session = Cookie('sid', cookie.value);
        }
        return (
          code: response!['code'] as int,
          body: response['body'] as String,
        );
      }
      final request = await _client.openUrl(method, _base.resolve(path));
      if (_session case final session?) request.cookies.add(session);
      if (form != null) {
        request.headers.set('X-CyberLink', '1');
        request.headers.set(
          HttpHeaders.contentTypeHeader,
          'application/x-www-form-urlencoded',
        );
        // The firmware reads Content-Length and does not accept chunked bodies.
        request.contentLength = form.length;
        request.add(form);
      }
      final response = await request.close();
      for (final cookie in response.cookies) {
        if (cookie.name == 'sid') _session = Cookie('sid', cookie.value);
      }
      final body = await response.transform(utf8.decoder).join();
      return (code: response.statusCode, body: body);
    }

    return run().timeout(const Duration(seconds: 8));
  }
}
