#pragma once

// PubSubClient 2.8 spins on available() while waiting for CONNACK. Let the
// single-core C6 service Wi-Fi without slowing down the normal MQTT loop.
class MqttNetwork : public WiFiClient {
public:
  bool handshaking = false;
  int available() override {
    int count = WiFiClient::available();
    if (handshaking && count == 0) delay(1);
    return count;
  }
};
