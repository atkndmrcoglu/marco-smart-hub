import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'blocs/ble_provisioning/ble_provisioning_bloc.dart';
import 'blocs/device/device_bloc.dart';
import 'blocs/device/device_event.dart';
import 'constants/theme.dart';
import 'screens/dashboard_screen.dart';
import 'services/api_service.dart';
import 'services/ble_service.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();

  final bleService = BleService();
  final apiService = ApiService();

  runApp(MarcoApp(
    bleService: bleService,
    apiService: apiService,
  ));
}

class MarcoApp extends StatelessWidget {
  final BleService bleService;
  final ApiService apiService;

  const MarcoApp({
    super.key,
    required this.bleService,
    required this.apiService,
  });

  @override
  Widget build(BuildContext context) {
    return MultiBlocProvider(
      providers: [
        BlocProvider<BleProvisioningBloc>(
          create: (_) => BleProvisioningBloc(
            bleService: bleService,
            apiService: apiService,
          ),
        ),
        BlocProvider<DeviceBloc>(
          create: (_) => DeviceBloc(
            apiService: apiService,
            bleService: bleService,
          )..add(const ConnectDeviceEvent()),
        ),
      ],
      child: MaterialApp(
        title: 'Marco Hub',
        debugShowCheckedModeBanner: false,
        theme: MarcoTheme.darkTheme,
        home: const DashboardScreen(),
      ),
    );
  }
}
