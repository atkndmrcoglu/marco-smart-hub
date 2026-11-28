import 'package:flutter/material.dart';
import '../blocs/device/device_state.dart';
import '../constants/theme.dart';

class ConnectionBadge extends StatelessWidget {
  final ConnectionMedium medium;
  final String ip;
  final int rssi;
  final VoidCallback? onTap;

  const ConnectionBadge({
    super.key,
    required this.medium,
    required this.ip,
    required this.rssi,
    this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    Color badgeColor;
    IconData icon;
    String label;

    switch (medium) {
      case ConnectionMedium.wifiWebSocket:
        badgeColor = MarcoTheme.accentEmerald;
        icon = Icons.wifi;
        label = "Wi-Fi • $ip";
        break;
      case ConnectionMedium.bleGatt:
        badgeColor = MarcoTheme.accentBlue;
        icon = Icons.bluetooth_connected;
        label = "BLE Local Fallback";
        break;
      case ConnectionMedium.disconnected:
      default:
        badgeColor = MarcoTheme.accentRuby;
        icon = Icons.cloud_off;
        label = "Disconnected";
        break;
    }

    return GestureDetector(
      onTap: onTap,
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
        decoration: BoxDecoration(
          color: badgeColor.withOpacity(0.15),
          borderRadius: BorderRadius.circular(16),
          border: Border.all(color: badgeColor.withOpacity(0.4)),
        ),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(icon, color: badgeColor, size: 14),
            const SizedBox(width: 6),
            Text(
              label,
              style: TextStyle(
                color: badgeColor,
                fontSize: 12,
                fontWeight: FontWeight.w600,
              ),
            ),
            if (medium == ConnectionMedium.wifiWebSocket && rssi != 0) ...[
              const SizedBox(width: 6),
              Text(
                "$rssi dBm",
                style: TextStyle(
                  color: badgeColor.withOpacity(0.8),
                  fontSize: 10,
                ),
              ),
            ]
          ],
        ),
      ),
    );
  }
}
