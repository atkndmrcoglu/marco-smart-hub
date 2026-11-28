import 'dart:async';
import 'dart:convert';
import 'package:http/http.dart' as http;
import 'package:web_socket_channel/web_socket_channel.dart';

class ApiService {
  WebSocketChannel? _wsChannel;
  StreamController<Map<String, dynamic>>? _wsStreamController;
  Timer? _pingTimer;

  // HTTP REST: Get device status
  Future<Map<String, dynamic>?> getStatus(String ip) async {
    try {
      final response = await http
          .get(Uri.parse('http://$ip/api/status'))
          .timeout(const Duration(seconds: 4));
      if (response.statusCode == 200) {
        return jsonDecode(response.body) as Map<String, dynamic>;
      }
    } catch (e) {
      print("REST getStatus error: $e");
    }
    return null;
  }

  // HTTP REST: Post device control
  Future<bool> sendControl(String ip, Map<String, dynamic> controlPayload) async {
    try {
      final response = await http
          .post(
            Uri.parse('http://$ip/api/control'),
            headers: {'Content-Type': 'application/json'},
            body: jsonEncode(controlPayload),
          )
          .timeout(const Duration(seconds: 4));
      return response.statusCode == 200;
    } catch (e) {
      print("REST sendControl error: $e");
      return false;
    }
  }

  // HTTP REST: Factory reset
  Future<bool> triggerReset(String ip) async {
    try {
      final response = await http
          .post(Uri.parse('http://$ip/api/reset'))
          .timeout(const Duration(seconds: 4));
      return response.statusCode == 200;
    } catch (e) {
      return false;
    }
  }

  // HTTP REST: Hardware self-test
  Future<bool> triggerTest(String ip) async {
    try {
      final response = await http
          .post(Uri.parse('http://$ip/api/test'))
          .timeout(const Duration(seconds: 4));
      return response.statusCode == 200;
    } catch (e) {
      return false;
    }
  }

  // WebSocket: Connect for real-time bidirectional sync
  Stream<Map<String, dynamic>> connectWebSocket(String ip, {int port = 81}) {
    disconnectWebSocket();
    _wsStreamController = StreamController<Map<String, dynamic>>.broadcast();

    try {
      final uri = Uri.parse('ws://$ip:$port/');
      _wsChannel = WebSocketChannel.connect(uri);

      _wsChannel!.stream.listen(
        (data) {
          try {
            if (data is String) {
              final json = jsonDecode(data) as Map<String, dynamic>;
              _wsStreamController?.add(json);
            }
          } catch (e) {
            print("WebSocket parse error: $e");
          }
        },
        onError: (err) {
          print("WebSocket error: $err");
          _wsStreamController?.addError(err);
        },
        onDone: () {
          print("WebSocket connection closed");
        },
      );
    } catch (e) {
      print("WebSocket connect exception: $e");
    }

    return _wsStreamController!.stream;
  }

  // WebSocket: Send control message
  void sendWsMessage(Map<String, dynamic> message) {
    if (_wsChannel != null) {
      _wsChannel!.sink.add(jsonEncode(message));
    }
  }

  void disconnectWebSocket() {
    _pingTimer?.cancel();
    _wsChannel?.sink.close();
    _wsChannel = null;
    _wsStreamController?.close();
    _wsStreamController = null;
  }
}
