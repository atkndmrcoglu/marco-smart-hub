import 'package:flutter_test/flutter_test.dart';
import 'package:marco_homepod/main.dart';
import 'package:marco_homepod/services/api_service.dart';
import 'package:marco_homepod/services/ble_service.dart';

void main() {
  testWidgets('MarcoApp renders dashboard title', (WidgetTester tester) async {
    await tester.pumpWidget(
      MarcoApp(
        bleService: BleService(),
        apiService: ApiService(),
      ),
    );
    expect(find.text('Marco Hub'), findsOneWidget);
  });
}
