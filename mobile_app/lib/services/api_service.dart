import 'dart:async';
import 'dart:convert';
import 'package:http/http.dart' as http;
import 'package:web_socket_channel/web_socket_channel.dart';

class ApiService {
  WebSocketChannel? _wsChannel;
  StreamController<Map<String, dynamic>>? _wsStreamController;
  bool _wsConnected = false;

  bool get isWsConnected => _wsConnected && _wsChannel != null;

  // HTTP REST: Get device status
  Future<Map<String, dynamic>?> getStatus(String ip) async {
    try {
      final response = await http
          .get(Uri.parse('http://$ip/api/status'))
          .timeout(const Duration(seconds: 3));
      if (response.statusCode == 200) {
        return jsonDecode(response.body) as Map<String, dynamic>;
      }
    } catch (e) {
      print("REST getStatus error ($ip): $e");
    }
    return null;
  }

  // HTTP REST: Post device control (returns updated device JSON on 200)
  Future<Map<String, dynamic>?> sendControl(
      String ip, Map<String, dynamic> controlPayload) async {
    try {
      final response = await http
          .post(
            Uri.parse('http://$ip/api/control'),
            headers: {'Content-Type': 'application/json'},
            body: jsonEncode(controlPayload),
          )
          .timeout(const Duration(seconds: 4));
      if (response.statusCode == 200) {
        return jsonDecode(response.body) as Map<String, dynamic>;
      }
    } catch (e) {
      print("REST sendControl error: $e");
    }
    return null;
  }

  // HTTP REST: Scan nearby 2.4 GHz Wi-Fi networks from hub
  Future<List<Map<String, dynamic>>> scanWifiNetworks(String ip) async {
    try {
      final response = await http
          .get(Uri.parse('http://$ip/api/wifi/scan'))
          .timeout(const Duration(seconds: 8));
      if (response.statusCode == 200) {
        final data = jsonDecode(response.body) as Map<String, dynamic>;
        final list = data['networks'] as List<dynamic>? ?? [];
        return list.whereType<Map<String, dynamic>>().toList();
      }
    } catch (e) {
      print("REST scanWifiNetworks error: $e");
    }
    return [];
  }

  // HTTP REST: Configure home Wi-Fi credentials via HTTP (e.g. over SoftAP 192.168.4.1)
  Future<bool> configureWifi(String ip, String ssid, String password) async {
    try {
      final response = await http
          .post(
            Uri.parse('http://$ip/api/wifi/configure'),
            headers: {'Content-Type': 'application/json'},
            body: jsonEncode({'ssid': ssid, 'password': password}),
          )
          .timeout(const Duration(seconds: 6));
      return response.statusCode == 200;
    } catch (e) {
      print("REST configureWifi error: $e");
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
    } catch (_) {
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
    } catch (_) {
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
      _wsConnected = true;

      _wsChannel!.stream.listen(
        (data) {
          _wsConnected = true;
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
          _wsConnected = false;
          _wsChannel = null;
          print("WebSocket error: $err");
        },
        onDone: () {
          _wsConnected = false;
          _wsChannel = null;
          print("WebSocket connection closed");
        },
      );
    } catch (e) {
      _wsConnected = false;
      _wsChannel = null;
      print("WebSocket connect exception: $e");
    }

    return _wsStreamController!.stream;
  }

  // WebSocket: Send control message
  bool sendWsMessage(Map<String, dynamic> message) {
    if (_wsConnected && _wsChannel != null) {
      try {
        _wsChannel!.sink.add(jsonEncode(message));
        return true;
      } catch (_) {
        _wsConnected = false;
        _wsChannel = null;
      }
    }
    return false;
  }

  void disconnectWebSocket() {
    _wsConnected = false;
    try {
      _wsChannel?.sink.close();
    } catch (_) {}
    _wsChannel = null;
    _wsStreamController?.close();
    _wsStreamController = null;
  }
}
