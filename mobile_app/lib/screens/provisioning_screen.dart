import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../blocs/ble_provisioning/ble_provisioning_bloc.dart';
import '../blocs/ble_provisioning/ble_provisioning_event.dart';
import '../blocs/ble_provisioning/ble_provisioning_state.dart';
import '../blocs/device/device_bloc.dart';
import '../blocs/device/device_event.dart';
import '../constants/theme.dart';

class ProvisioningScreen extends StatefulWidget {
  const ProvisioningScreen({super.key});

  @override
  State<ProvisioningScreen> createState() => _ProvisioningScreenState();
}

class _ProvisioningScreenState extends State<ProvisioningScreen> {
  final TextEditingController _ssidController = TextEditingController();
  final TextEditingController _passController = TextEditingController();
  bool _obscurePass = true;

  @override
  void initState() {
    super.initState();
    final deviceBloc = context.read<DeviceBloc>();
    final bleBloc = context.read<BleProvisioningBloc>();
    if (deviceBloc.state.isWifi && deviceBloc.currentIp != null) {
      // Already connected over Wi-Fi (e.g. SoftAP 192.168.4.1), scan networks via HTTP too
      bleBloc.add(RequestWifiNetworksScanEvent(httpIpFallback: deviceBloc.currentIp));
    }
    bleBloc.add(StartBleScanEvent());
  }

  @override
  void dispose() {
    _ssidController.dispose();
    _passController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final deviceState = context.watch<DeviceBloc>().state;
    final hasHttpFallback = deviceState.isWifi && deviceState.device.ip.isNotEmpty;

    return Scaffold(
      backgroundColor: MarcoTheme.background,
      appBar: AppBar(
        title: const Text("Connect & Wi-Fi Setup"),
        leading: IconButton(
          icon: const Icon(Icons.close),
          onPressed: () => Navigator.of(context).pop(),
        ),
      ),
      body: BlocConsumer<BleProvisioningBloc, BleProvisioningState>(
        listener: (context, state) {
          if (state.status == BleProvisioningStatus.connected) {
            context.read<DeviceBloc>().add(const ConnectDeviceEvent());
          } else if (state.status == BleProvisioningStatus.provisionedSuccess &&
              state.assignedIp != null) {
            context.read<DeviceBloc>().add(ConnectDeviceEvent(ip: state.assignedIp));
          }
        },
        builder: (context, state) {
          return Padding(
            padding: const EdgeInsets.symmetric(horizontal: 24.0, vertical: 16.0),
            child: _buildStep(state, hasHttpFallback, deviceState.device.ip),
          );
        },
      ),
    );
  }

  Widget _buildStep(
      BleProvisioningState state, bool hasHttpFallback, String currentHttpIp) {
    // If connected via SoftAP Wi-Fi (192.168.4.1), allow configuring Home Wi-Fi immediately
    if ((state.status == BleProvisioningStatus.scanning ||
            state.status == BleProvisioningStatus.idle) &&
        hasHttpFallback) {
      return _buildWifiInputView(state, httpIpFallback: currentHttpIp);
    }

    switch (state.status) {
      case BleProvisioningStatus.idle:
      case BleProvisioningStatus.scanning:
        return _buildScanningView(state);

      case BleProvisioningStatus.connecting:
        return _buildConnectingView();

      case BleProvisioningStatus.connected:
        return _buildWifiInputView(state);

      case BleProvisioningStatus.provisioning:
        return _buildProvisioningProgressView(state);

      case BleProvisioningStatus.provisionedSuccess:
        return _buildSuccessView(state);

      case BleProvisioningStatus.error:
      default:
        return _buildErrorView(state);
    }
  }

  Widget _buildScanningView(BleProvisioningState state) {
    return Column(
      mainAxisAlignment: MainAxisAlignment.center,
      children: [
        const SizedBox(height: 16),
        Stack(
          alignment: Alignment.center,
          children: [
            Container(
              width: 130,
              height: 130,
              decoration: BoxDecoration(
                shape: BoxShape.circle,
                color: MarcoTheme.accentViolet.withOpacity(0.1),
                border: Border.all(
                    color: MarcoTheme.accentViolet.withOpacity(0.3), width: 2),
              ),
            ),
            const SizedBox(
              width: 110,
              height: 110,
              child: CircularProgressIndicator(
                strokeWidth: 2.5,
                valueColor:
                    AlwaysStoppedAnimation<Color>(MarcoTheme.accentViolet),
              ),
            ),
            const Icon(Icons.bluetooth_searching,
                color: MarcoTheme.accentViolet, size: 44),
          ],
        ),
        const SizedBox(height: 28),
        const Text(
          "Searching for Marco Hub",
          style: TextStyle(
            color: MarcoTheme.textPrimary,
            fontSize: 22,
            fontWeight: FontWeight.bold,
          ),
        ),
        const SizedBox(height: 8),
        const Text(
          "Tap Connect next to \"Marco-Hub-Setup\" below to pair & set up your Home Wi-Fi.",
          textAlign: TextAlign.center,
          style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 14),
        ),
        const SizedBox(height: 28),
        Expanded(
          child: state.discoveredDevices.isEmpty
              ? Center(
                  child: Column(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      const Text(
                        "Listening for \"Marco-Hub-Setup\"...",
                        style: TextStyle(color: MarcoTheme.textMuted),
                      ),
                      const SizedBox(height: 16),
                      TextButton.icon(
                        onPressed: () {
                          context
                              .read<BleProvisioningBloc>()
                              .add(StartBleScanEvent());
                        },
                        icon: const Icon(Icons.refresh,
                            color: MarcoTheme.accentCyan),
                        label: const Text("Rescan Bluetooth",
                            style: TextStyle(color: MarcoTheme.accentCyan)),
                      ),
                    ],
                  ),
                )
              : ListView.builder(
                  itemCount: state.discoveredDevices.length,
                  itemBuilder: (context, index) {
                    final res = state.discoveredDevices[index];
                    final name = res.device.platformName.isNotEmpty
                        ? res.device.platformName
                        : (res.advertisementData.advName.isNotEmpty
                            ? res.advertisementData.advName
                            : "Marco-Hub-Setup");
                    return Container(
                      margin: const EdgeInsets.only(bottom: 12),
                      decoration: BoxDecoration(
                        color: MarcoTheme.surfaceCard,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: MarcoTheme.surfaceBorder),
                      ),
                      child: ListTile(
                        leading: const CircleAvatar(
                          backgroundColor: MarcoTheme.surface,
                          child:
                              Icon(Icons.speaker, color: MarcoTheme.accentCyan),
                        ),
                        title: Text(
                          name,
                          style: const TextStyle(fontWeight: FontWeight.w600),
                        ),
                        subtitle: Text("Signal: ${res.rssi} dBm"),
                        trailing: ElevatedButton(
                          style: ElevatedButton.styleFrom(
                            backgroundColor: MarcoTheme.accentCyan,
                            foregroundColor: Colors.black,
                            shape: RoundedRectangleBorder(
                              borderRadius: BorderRadius.circular(12),
                            ),
                          ),
                          onPressed: () {
                            context
                                .read<BleProvisioningBloc>()
                                .add(ConnectToHubEvent(res.device));
                          },
                          child: const Text("Connect"),
                        ),
                      ),
                    );
                  },
                ),
        ),
      ],
    );
  }

  Widget _buildConnectingView() {
    return const Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          CircularProgressIndicator(color: MarcoTheme.accentCyan),
          SizedBox(height: 24),
          Text(
            "Connecting to Marco Hub...",
            style: TextStyle(color: MarcoTheme.textPrimary, fontSize: 18),
          ),
        ],
      ),
    );
  }

  Widget _buildWifiInputView(BleProvisioningState state,
      {String? httpIpFallback}) {
    return SingleChildScrollView(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const SizedBox(height: 8),
          const Text(
            "Connect to Home Wi-Fi",
            style: TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 22,
              fontWeight: FontWeight.bold,
            ),
          ),
          const SizedBox(height: 6),
          const Text(
            "Select your 2.4 GHz Home Wi-Fi below. Once connected, Marco works standalone even without your phone and streams music directly.",
            style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 13),
          ),
          const SizedBox(height: 20),

          // Scanned 2.4 GHz Wi-Fi Networks Header
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              const Text(
                "AVAILABLE 2.4 GHZ NETWORKS",
                style: TextStyle(
                  color: MarcoTheme.textSecondary,
                  fontSize: 12,
                  fontWeight: FontWeight.bold,
                  letterSpacing: 0.8,
                ),
              ),
              TextButton.icon(
                onPressed: state.isScanningWifi
                    ? null
                    : () {
                        context.read<BleProvisioningBloc>().add(
                              RequestWifiNetworksScanEvent(
                                  httpIpFallback: httpIpFallback),
                            );
                      },
                icon: state.isScanningWifi
                    ? const SizedBox(
                        width: 14,
                        height: 14,
                        child: CircularProgressIndicator(
                            strokeWidth: 2, color: MarcoTheme.accentCyan),
                      )
                    : const Icon(Icons.refresh,
                        size: 16, color: MarcoTheme.accentCyan),
                label: Text(
                  state.isScanningWifi ? "Scanning..." : "Refresh",
                  style: const TextStyle(
                      color: MarcoTheme.accentCyan, fontSize: 12),
                ),
              ),
            ],
          ),

          if (state.wifiNetworks.isNotEmpty)
            Container(
              constraints: const BoxConstraints(maxHeight: 190),
              margin: const EdgeInsets.only(bottom: 18),
              decoration: BoxDecoration(
                color: MarcoTheme.surfaceCard,
                borderRadius: BorderRadius.circular(16),
                border: Border.all(color: MarcoTheme.surfaceBorder),
              ),
              child: ListView.separated(
                shrinkWrap: true,
                itemCount: state.wifiNetworks.length,
                separatorBuilder: (_, __) =>
                    const Divider(height: 1, color: MarcoTheme.surfaceBorder),
                itemBuilder: (context, idx) {
                  final net = state.wifiNetworks[idx];
                  final ssid = net['ssid']?.toString() ?? '';
                  final rssi = (net['rssi'] as num?)?.toInt() ?? -70;
                  final secure = net['secure'] == true;
                  final isSelected = _ssidController.text == ssid;

                  return ListTile(
                    dense: true,
                    leading: Icon(
                      rssi > -60
                          ? Icons.wifi
                          : (rssi > -75 ? Icons.wifi_2_bar : Icons.wifi_1_bar),
                      color: isSelected
                          ? MarcoTheme.accentCyan
                          : MarcoTheme.textSecondary,
                    ),
                    title: Text(
                      ssid,
                      style: TextStyle(
                        color: MarcoTheme.textPrimary,
                        fontWeight:
                            isSelected ? FontWeight.bold : FontWeight.normal,
                      ),
                    ),
                    subtitle: Text("$rssi dBm",
                        style: const TextStyle(fontSize: 11)),
                    trailing: secure
                        ? const Icon(Icons.lock_outline,
                            size: 16, color: MarcoTheme.textMuted)
                        : null,
                    onTap: () {
                      setState(() {
                        _ssidController.text = ssid;
                      });
                    },
                  );
                },
              ),
            )
          else if (!state.isScanningWifi)
            const Padding(
              padding: EdgeInsets.only(bottom: 14),
              child: Text(
                "Tap Refresh to scan nearby 2.4 GHz networks, or type your Wi-Fi name below.",
                style: TextStyle(color: MarcoTheme.textMuted, fontSize: 12),
              ),
            ),

          // SSID Input
          TextField(
            controller: _ssidController,
            style: const TextStyle(color: MarcoTheme.textPrimary),
            decoration: InputDecoration(
              labelText: "Home Wi-Fi Name (SSID)",
              labelStyle: const TextStyle(color: MarcoTheme.textSecondary),
              prefixIcon: const Icon(Icons.wifi, color: MarcoTheme.accentCyan),
              filled: true,
              fillColor: MarcoTheme.surfaceCard,
              border: OutlineInputBorder(
                borderRadius: BorderRadius.circular(16),
                borderSide: const BorderSide(color: MarcoTheme.surfaceBorder),
              ),
            ),
          ),
          const SizedBox(height: 14),

          // Password Input
          TextField(
            controller: _passController,
            obscureText: _obscurePass,
            style: const TextStyle(color: MarcoTheme.textPrimary),
            decoration: InputDecoration(
              labelText: "Wi-Fi Password",
              labelStyle: const TextStyle(color: MarcoTheme.textSecondary),
              prefixIcon:
                  const Icon(Icons.lock_outline, color: MarcoTheme.accentCyan),
              suffixIcon: IconButton(
                icon: Icon(
                  _obscurePass ? Icons.visibility_off : Icons.visibility,
                  color: MarcoTheme.textSecondary,
                ),
                onPressed: () => setState(() => _obscurePass = !_obscurePass),
              ),
              filled: true,
              fillColor: MarcoTheme.surfaceCard,
              border: OutlineInputBorder(
                borderRadius: BorderRadius.circular(16),
                borderSide: const BorderSide(color: MarcoTheme.surfaceBorder),
              ),
            ),
          ),
          const SizedBox(height: 24),

          SizedBox(
            width: double.infinity,
            height: 52,
            child: ElevatedButton(
              style: ElevatedButton.styleFrom(
                backgroundColor: MarcoTheme.accentCyan,
                foregroundColor: Colors.black,
                shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(16)),
              ),
              onPressed: () {
                final ssid = _ssidController.text.trim();
                final pass = _passController.text.trim();
                if (ssid.isNotEmpty) {
                  context.read<BleProvisioningBloc>().add(
                        SubmitWifiCredentialsEvent(
                          ssid: ssid,
                          password: pass,
                          httpIpFallback: httpIpFallback,
                        ),
                      );
                }
              },
              child: const Text(
                "Save & Connect Home Wi-Fi",
                style: TextStyle(fontSize: 16, fontWeight: FontWeight.bold),
              ),
            ),
          ),
          const SizedBox(height: 12),
          SizedBox(
            width: double.infinity,
            height: 46,
            child: OutlinedButton(
              style: OutlinedButton.styleFrom(
                foregroundColor: MarcoTheme.textSecondary,
                side: const BorderSide(color: MarcoTheme.surfaceBorder),
                shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(16)),
              ),
              onPressed: () {
                context.read<DeviceBloc>().add(const ConnectDeviceEvent());
                Navigator.of(context).pop();
              },
              child: const Text("Control Directly Now (Skip Home Wi-Fi)"),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildProvisioningProgressView(BleProvisioningState state) {
    return Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          const CircularProgressIndicator(color: MarcoTheme.accentCyan),
          const SizedBox(height: 24),
          Text(
            "Connecting Marco to \"${state.ssid}\"...",
            textAlign: TextAlign.center,
            style: const TextStyle(color: MarcoTheme.textPrimary, fontSize: 18),
          ),
          const SizedBox(height: 8),
          const Text(
            "Saving credentials to NVS for standalone operation & obtaining Home IP...",
            textAlign: TextAlign.center,
            style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 14),
          ),
        ],
      ),
    );
  }

  Widget _buildSuccessView(BleProvisioningState state) {
    return Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Container(
            padding: const EdgeInsets.all(20),
            decoration: BoxDecoration(
              color: MarcoTheme.accentEmerald.withOpacity(0.2),
              shape: BoxShape.circle,
            ),
            child: const Icon(Icons.check,
                color: MarcoTheme.accentEmerald, size: 56),
          ),
          const SizedBox(height: 24),
          const Text(
            "Connected to Home Wi-Fi!",
            style: TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 22,
              fontWeight: FontWeight.bold,
            ),
          ),
          const SizedBox(height: 8),
          Text(
            "Hub IP: ${state.assignedIp}",
            style: const TextStyle(color: MarcoTheme.accentCyan, fontSize: 16),
          ),
          const SizedBox(height: 8),
          const Text(
            "Make sure your iPhone is also connected to your Home Wi-Fi to stream songs & control over Wi-Fi.",
            textAlign: TextAlign.center,
            style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 13),
          ),
          const SizedBox(height: 32),
          SizedBox(
            width: double.infinity,
            height: 52,
            child: ElevatedButton(
              style: ElevatedButton.styleFrom(
                backgroundColor: MarcoTheme.accentEmerald,
                foregroundColor: Colors.black,
                shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(16)),
              ),
              onPressed: () {
                context
                    .read<DeviceBloc>()
                    .add(ConnectDeviceEvent(ip: state.assignedIp));
                Navigator.of(context).pop();
              },
              child: const Text(
                "Open Dashboard",
                style: TextStyle(fontSize: 16, fontWeight: FontWeight.bold),
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildErrorView(BleProvisioningState state) {
    return Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          const Icon(Icons.error_outline,
              color: MarcoTheme.accentRuby, size: 56),
          const SizedBox(height: 20),
          const Text(
            "Setup Notice",
            style: TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 20,
              fontWeight: FontWeight.bold,
            ),
          ),
          const SizedBox(height: 8),
          Text(
            state.errorMessage ?? "An unknown error occurred during setup.",
            textAlign: TextAlign.center,
            style: const TextStyle(color: MarcoTheme.textSecondary, fontSize: 14),
          ),
          const SizedBox(height: 32),
          ElevatedButton(
            style: ElevatedButton.styleFrom(
              backgroundColor: MarcoTheme.accentCyan,
              foregroundColor: Colors.black,
            ),
            onPressed: () {
              context
                  .read<BleProvisioningBloc>()
                  .add(ResetProvisioningStateEvent());
              context.read<BleProvisioningBloc>().add(StartBleScanEvent());
            },
            child: const Text("Try Again"),
          )
        ],
      ),
    );
  }
}
