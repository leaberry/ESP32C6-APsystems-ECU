void handleWebSocketMessage(void *arg, uint8_t *data, size_t len) {
  AwsFrameInfo *info = (AwsFrameInfo*)arg;
  if (!info->final || info->index != 0 || info->len != len ||
      info->opcode != WS_TEXT || len < 3 || len >= sizeof(txBuffer))
    return;
  char buffer[sizeof(txBuffer)] = {};
  memcpy(buffer, data, len);
  const char *cmd = buffer + 3;
  auto submit = [&](Job job, int slot = -1, int watts = 0, const char *frame = nullptr) {
    consoleQueueText(operations.submit(job, slot, watts, frame) ? "Command queued" : "ECU busy or invalid inverter");
  };
  if (!strncasecmp(cmd, "INV_REBOOT", 10)) {
    consoleQueueText("REBOOT_INVERTER=x uses a zero-based inverter number. This command is untested.");
  } else if (!strncasecmp(cmd, "REBOOT_INVERTER=", 16)) {
    submit(Job::RebootInverter, consoleSlot(cmd + 16));
  } else if (!strncasecmp(cmd, "POLL=", 5)) {
    int slot = consoleSlot(cmd + 5);
    if (slot == 9) submit(Job::PollAll);
    else submit(Job::Poll, slot);
  } else if (!strncasecmp(cmd, "QUERY=", 6)) {
    int slot = consoleSlot(cmd + 6);
    if (!inverterSupportsThrottle(slot)) consoleQueueText("Invalid inverter or unsupported limit readback");
    else submit(Job::Query, slot);
  } else if (!strncasecmp(cmd, "THROTTLE=", 9)) {
    int slot = cmd[9] - '0';
    int watts = cmd[10] == '-' ? atoi(cmd + 11) : 0;
    if (!inverterSupportsThrottle(slot) || watts < 20 || watts > 500)
      consoleQueueText("Invalid or unsupported throttle request");
    else submit(Job::Limit, slot, watts);
  } else if (!strncasecmp(cmd, "EDIT=", 5)) {
    RosterEdit edit;
    if (!edit.acquired) return consoleQueueText("ECU busy");
    int slot = cmd[5] - '0';
    if (slot < 0 || slot >= inverterCount || cmd[6] != '-' ||
        strspn(cmd + 7, "0123456789abcdefABCDEF") != 4)
      return consoleQueueText("Expected EDIT=0-AABB");
    String path = "/Inv_Prop" + String(slot) + ".str";
    inverters saved = Inv_Prop[slot];
    memcpy(Inv_Prop[slot].invID, cmd + 7, 4);
    if (!writeStruct(path, slot)) {
      Inv_Prop[slot] = saved;
      consoleQueueText("Inverter save failed");
    }
  } else if (!strncasecmp(cmd, "HEALTH", 6)) submit(Job::Health);
  else if (!strncasecmp(cmd, "TESTMQTT", 8)) submit(Job::TestBroker);
  else if (!strncasecmp(cmd, "CLEAR", 5)) consoleQueueText("clearWindow");
  else if (!strncasecmp(cmd, "FILES", 5)) submit(Job::Files);
  else if (!strncasecmp(cmd, "ZBT=", 4)) submit(Job::TestFrame, -1, 0, buffer);
  else if (!strncasecmp(cmd, "SENDRAW=", 8)) submit(Job::RawFrame, -1, 0, buffer);
  else if (!strncasecmp(cmd, "ERASE", 5) || !strncasecmp(cmd, "DELETE=", 7))
    consoleQueueText("Use Menu > Inverters to remove an inverter.");
  else if (!strncasecmp(cmd, "DIAG", 4)) {
    diagNose = (diagNose + 1) % 3;
    consoleQueueText("set diagnose to " + String(diagNose));
    write_eeprom();
  } else if (!strncasecmp(cmd, "INIT_N", 6)) submit(Job::Coordinator);
  else consoleQueueText("Unknown command");
}

void onEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type,
             void *arg, uint8_t *data, size_t len) {
    //Serial.println("onEvent triggered");
    switch (type) {
      case WS_EVT_CONNECT:
        diagNose = 1;
        //Serial.printf("WebSocket client #%u connected from %s\n", client->id(), client->remoteIP().toString().c_str());
        break;
      case WS_EVT_DISCONNECT:
        if (ws.count() <= 1) diagNose = 0;
        //Serial.printf("WebSocket client #%u disconnected\n", client->id());
        break;
      case WS_EVT_DATA:
        //Serial.println("WebSocket received data");
        handleWebSocketMessage(arg, data, len);
        break;
      case WS_EVT_PONG:
      case WS_EVT_ERROR:
        break;
  }
}

void initWebSocket() {
  consoleTransportBegin();
  ws.setAuthentication("admin", pswd, AsyncAuthType::AUTH_BASIC);
  ws.onEvent(onEvent);
  server.addHandler(&ws);
}
