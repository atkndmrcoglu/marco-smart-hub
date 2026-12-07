import 'dart:io';

class LocalAudioStreamerService {
  HttpServer? _server;

  Future<String?> hostAudioFile(
    String filePath, {
    required String? targetHubIp,
  }) async {
    final file = File(filePath);
    if (!await file.exists()) return null;

    await dispose();

    final interfaceAddress = await _findReachableInterface(targetHubIp);
    if (interfaceAddress == null) return null;

    try {
      _server = await HttpServer.bind(interfaceAddress, 0);
      _server!.listen((request) async {
        if (request.method != 'GET') {
          request.response.statusCode = HttpStatus.methodNotAllowed;
          await request.response.close();
          return;
        }

        try {
          request.response.headers.contentType =
              file.path.toLowerCase().endsWith('.wav')
                  ? ContentType('audio', 'wav')
                  : ContentType('audio', 'mpeg');
          request.response.headers.set(HttpHeaders.acceptRangesHeader, 'bytes');
          await request.response.addStream(file.openRead());
        } catch (_) {
          request.response.statusCode = HttpStatus.internalServerError;
        }
        await request.response.close();
      });

      return 'http://${interfaceAddress.address}:${_server!.port}/song';
    } catch (_) {
      await dispose();
      return null;
    }
  }

  Future<InternetAddress?> _findReachableInterface(String? targetHubIp) async {
    final interfaces = await NetworkInterface.list(
      type: InternetAddressType.IPv4,
      includeLoopback: false,
      includeLinkLocal: false,
    );

    if (targetHubIp != null && targetHubIp.isNotEmpty) {
      final parts = targetHubIp.split('.');
      if (parts.length == 4) {
        final prefix = '${parts[0]}.${parts[1]}.${parts[2]}';
        for (final interface in interfaces) {
          for (final address in interface.addresses) {
            if (address.address.startsWith('$prefix.')) return address;
          }
        }
      }
    }

    for (final interface in interfaces) {
      if (interface.addresses.isNotEmpty) return interface.addresses.first;
    }
    return null;
  }

  Future<void> dispose() async {
    await _server?.close(force: true);
    _server = null;
  }
}
