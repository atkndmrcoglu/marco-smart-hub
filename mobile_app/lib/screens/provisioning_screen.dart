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
    // Start BLE scan automatically upon opening the wizard
    context.read<BleProvisioningBloc>().add(StartBleScanEvent());
  }

  @override
  void dispose() {
    _ssidController.dispose();
    _passController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: MarcoTheme.background,
      appBar: AppBar(
        title: const Text("Marco Hub Setup"),
        leading: IconButton(
          icon: const Icon(Icons.close),
          onPressed: () => Navigator.of(context).pop(),
        ),
      ),
      body: BlocConsumer<BleProvisioningBloc, BleProvisioningState>(
        listener: (context, state) {
          if (state.status == BleProvisioningStatus.provisionedSuccess &&
              state.assignedIp != null) {
            // Automatically connect DeviceBloc to the newly assigned IP
            context.read<DeviceBloc>().add(ConnectDeviceEvent(ip: state.assignedIp));
          }
        },
        builder: (context, state) {
          return Padding(
            padding: const EdgeInsets.symmetric(horizontal: 24.0, vertical: 16.0),
            child: _buildStep(state),
          );
        },
      ),
    );
  }

  Widget _buildStep(BleProvisioningState state) {
    switch (state.status) {
      case BleProvisioningStatus.idle:
      case BleProvisioningStatus.scanning:
        return _buildScanningView(state);

      case BleProvisioningStatus.connecting:
        return _buildConnectingView();

      case BleProvisioningStatus.connected:
        return _buildWifiInputView();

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
        const SizedBox(height: 20),
        Stack(
          alignment: Alignment.center,
          children: [
            Container(
              width: 140,
              height: 140,
              decoration: BoxDecoration(
                shape: BoxShape.circle,
                color: MarcoTheme.accentViolet.withOpacity(0.1),
                border: Border.all(color: MarcoTheme.accentViolet.withOpacity(0.3), width: 2),
              ),
            ),
            const SizedBox(
              width: 120,
              height: 120,
              child: CircularProgressIndicator(
                strokeWidth: 2.5,
                valueColor: AlwaysStoppedAnimation<Color>(MarcoTheme.accentViolet),
              ),
            ),
            const Icon(Icons.bluetooth_searching, color: MarcoTheme.accentViolet, size: 48),
          ],
        ),
        const SizedBox(height: 32),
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
          "Make sure your ESP32-C6 hub is powered on and within Bluetooth range.",
          textAlign: TextAlign.center,
          style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 14),
        ),
        const SizedBox(height: 32),

        // Discovered Devices List
        Expanded(
          child: state.discoveredDevices.isEmpty
              ? const Center(
                  child: Text(
                    "Listening for \"Marco-Hub-Setup\"...",
                    style: TextStyle(color: MarcoTheme.textMuted),
                  ),
                )
              : ListView.builder(
                  itemCount: state.discoveredDevices.length,
                  itemBuilder: (context, index) {
                    final res = state.discoveredDevices[index];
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
                          child: Icon(Icons.speaker, color: MarcoTheme.accentCyan),
                        ),
                        title: Text(
                          res.device.platformName.isNotEmpty
                              ? res.device.platformName
                              : "Marco Hub",
                          style: const TextStyle(fontWeight: FontWeight.w600),
                        ),
                        subtitle: Text("RSSI: ${res.rssi} dBm"),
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

  Widget _buildWifiInputView() {
    return SingleChildScrollView(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const SizedBox(height: 16),
          const Text(
            "Configure Wi-Fi",
            style: TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 24,
              fontWeight: FontWeight.bold,
            ),
          ),
          const SizedBox(height: 6),
          const Text(
            "Enter your local 2.4 GHz Wi-Fi credentials to connect Marco to your home network.",
            style: TextStyle(color: MarcoTheme.textSecondary, fontSize: 14),
          ),
          const SizedBox(height: 32),

          // SSID
          TextField(
            controller: _ssidController,
            style: const TextStyle(color: MarcoTheme.textPrimary),
            decoration: InputDecoration(
              labelText: "Wi-Fi Network Name (SSID)",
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
          const SizedBox(height: 18),

          // Password
          TextField(
            controller: _passController,
            obscureText: _obscurePass,
            style: const TextStyle(color: MarcoTheme.textPrimary),
            decoration: InputDecoration(
              labelText: "Wi-Fi Password",
              labelStyle: const TextStyle(color: MarcoTheme.textSecondary),
              prefixIcon: const Icon(Icons.lock_outline, color: MarcoTheme.accentCyan),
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
          const SizedBox(height: 36),

          SizedBox(
            width: double.infinity,
            height: 52,
            child: ElevatedButton(
              style: ElevatedButton.styleFrom(
                backgroundColor: MarcoTheme.accentCyan,
                foregroundColor: Colors.black,
                shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
              ),
              onPressed: () {
                final ssid = _ssidController.text.trim();
                final pass = _passController.text.trim();
                if (ssid.isNotEmpty) {
                  context.read<BleProvisioningBloc>().add(
                        SubmitWifiCredentialsEvent(ssid: ssid, password: pass),
                      );
                }
              },
              child: const Text(
                "Save & Connect Hub",
                style: TextStyle(fontSize: 16, fontWeight: FontWeight.bold),
              ),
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
            style: const TextStyle(color: MarcoTheme.textPrimary, fontSize: 18),
          ),
          const SizedBox(height: 8),
          const Text(
            "Storing credentials to NVS and verifying IP assignment...",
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
            child: const Icon(Icons.check, color: MarcoTheme.accentEmerald, size: 56),
          ),
          const SizedBox(height: 24),
          const Text(
            "Marco Hub Connected!",
            style: TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 22,
              fontWeight: FontWeight.bold,
            ),
          ),
          const SizedBox(height: 8),
          Text(
            "Assigned IP Address: ${state.assignedIp}",
            style: const TextStyle(color: MarcoTheme.accentCyan, fontSize: 16),
          ),
          const SizedBox(height: 36),
          SizedBox(
            width: double.infinity,
            height: 52,
            child: ElevatedButton(
              style: ElevatedButton.styleFrom(
                backgroundColor: MarcoTheme.accentEmerald,
                foregroundColor: Colors.black,
                shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
              ),
              onPressed: () {
                Navigator.of(context).pop();
              },
              child: const Text(
                "Go to Dashboard",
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
          const Icon(Icons.error_outline, color: MarcoTheme.accentRuby, size: 56),
          const SizedBox(height: 20),
          const Text(
            "Provisioning Failed",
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
              context.read<BleProvisioningBloc>().add(ResetProvisioningStateEvent());
              context.read<BleProvisioningBloc>().add(StartBleScanEvent());
            },
            child: const Text("Try Again"),
          )
        ],
      ),
    );
  }
}
