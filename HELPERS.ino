// flash the led
void ledblink(int i, int wacht) {
  for(int x=0; x<i; x++) {
    digitalWrite(led_onb, LED_AAN);
    delay(wacht);
    digitalWrite(led_onb, LED_UIT);
    delay(wacht);
   }
}


void empty_serial() { // remove any remaining data in serial buffer
  while(Serial.available()) {
    Serial.read();
  }
}
void delayedReset() {
  clearStoredWifiCredentials();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  SPIFFS.end();       // Recommended before formatting
  SPIFFS.format();
  ESP.restart();
}

void flashErase(AsyncWebServerRequest *request) {
// call this from the portal to erase the wifi and the flash
     confirm();
     request->send(200, "text/html", toSend);
     resetTicker.once(3.0, delayedReset); // 1-second delay
}

void eventSend(byte what) {
  if (what == 1) {
      events.send( "general", "message"); //getGeneral triggered            
  } else 
     if (what == 2) {
     events.send( "getall", "message"); //getAll triggered
  } else {  
     events.send( "reload", "message"); // both triggered
  }
}

int readInverterfiles() {
  // we must try to read from 0 to 8 because in some situations there can be a gap
  int count =0;
  for (int x=0; x < 9; x++) 
  {
  String bestand = "/Inv_Prop" + String(x) + ".str";  
  //consoleOut("reading file " + bestand);
      if (!leesStruct(bestand)) 
      { 
        // if the file not exists we break
        consoleOut("no file " + bestand); 
        //break;
      } else { count += 1; }
  }
  return count;
}

void applyOperatorLimit(int whichInv) {
  bool applied = setMaxPower(whichInv);
  if (!applied) desiredThrottle[whichInv] = -1;
  String message = "throttle inv " + String(whichInv) + (applied ? " success" : " failed");
  Update_Log(2, message.c_str());
  if (!savePowerLimit(whichInv, desiredThrottle[whichInv])) {
    consoleOut("Power-limit storage failed for inverter " + String(whichInv));
    Update_Log(2, "limit save failed");
  }
}
    
void runOperation(const Operation &op, StateLock &lock) {
  if (!Operations::current(op)) {
    if (op.job == Job::Pair) pendingPairInverter = -1;
    consoleOut("Command cancelled because the inverter changed");
    return;
  }
  switch (op.job) {
    case Job::Pair: pairOnActionflag(); break;
    case Job::GridApply:
    case Job::GridRead:
    case Job::GridRestore: gridProfileHandleAction(op.job, op.slot); break;
    case Job::Coordinator: coordinator(true); break;
    case Job::Limit:
      desiredThrottle[op.slot] = op.watts;
      applyOperatorLimit(op.slot);
      break;
    case Job::RebootInverter: inverterReboot(op.slot); break;
    case Job::Health: healthCheck(); break;
    case Job::TestFrame:
    case Job::RawFrame:
      strlcpy(txBuffer, op.frame, sizeof(txBuffer));
      if (op.job == Job::TestFrame) testMessage(true);
      else rawMessage(true);
      break;
    case Job::Files: showDir(); break;
    case Job::Poll:
      polling(op.slot, lock);
      if (polled[op.slot]) inverterInfoMaybeQuery(op.slot);
      eventSend(2);
      break;
    case Job::Query: querying(op.slot); break;
    case Job::PollAll:
      ledblink(1,100);
      pollSchedulerRequest(true);
      break;
    case Job::TestBroker: {
        ledblink(1,100);
        // always first drop the existing connection
        MQTT_Client.disconnect();
        consoleQueueText("dropped connection");
        delay(100);
        char Mqtt_send[40] = {0};
       
        if(mqttConnect() ) {
        String toMQTT=""; // if we are connected we do this
        
        strlcpy(Mqtt_send, Mqtt_outTopic, sizeof(Mqtt_send));
        size_t topicLength = strlen(Mqtt_send);
        if (topicLength > 0 && Mqtt_send[topicLength - 1] == '/')
          strlcat(Mqtt_send, String(Inv_Prop[0].invIdx).c_str(), sizeof(Mqtt_send));
        toMQTT = "{\"test\":\"" + String(Mqtt_send) + "\"}";
        
        if(Mqtt_Format == 5) toMQTT = "field1=12.3&field4=44.4&status=MQTTPUBLISH";
        
        if( MQTT_Client.publish (Mqtt_outTopic, toMQTT.c_str() ) ) {
            consoleQueueText("sent mqtt message : " + toMQTT);
        } else {
            consoleQueueText("sending mqtt message failed : " + toMQTT);
        }
      } 
     // the not connected message is displayed by mqttConnect()
    }


  }
}

void dispatchCommands(StateLock &lock) {
  Operation op;
  if (operations.claim(op)) {
    runOperation(op, lock);
    operations.finish();
    return;
  }
  if (operations.busy()) return;
  if (buttonPending.exchange(false)) buttonPressed();
  if (setupRequested.exchange(false)) {
    delay(1000);
    clearStoredWifiCredentials();
    WiFi.disconnect(true, true);
    ESP.restart();
  }
  if (actionFlag.exchange(0) == 10) {
    delay(2000);
    saveReturnUrl();
    ESP.restart();
  }
  if (mqttChanged.exchange(false)) {
    MQTT_Client.disconnect();
    MQTT_Client.setServer(Mqtt_Broker, atoi(Mqtt_Port));
    MQTT_Client.setCallback(MQTT_Receive_Callback);
    legacyOutbox.retrying = false;
  }
  if (timeChanged.exchange(false)) getTijd();
}


void poll_all() {
 // Compatibility entry point: schedule rather than blocking the application
 // for an entire fleet round.
 pollSchedulerRequest(true);
 }

String getChipId(bool sec) {
    uint32_t chipId = 0;
    for(int i=0; i<17; i=i+8) {
    chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
  }
  if(sec) return String(chipId); else return "ESP32-ECU-" + String(chipId);
}

void showDir() {
    char temp[50]={0};
    File root = SPIFFS.open("/");
    File file = root.openNextFile();
    while (file) {
      sprintf(temp, "%s  size %u<br>" , file.name(), file.size() );
      consoleOut(String(temp));
      delay(100);
      file = root.openNextFile();
    }
  }

struct ConsoleQueueLine {
  char text[192];
};

QueueHandle_t consoleOutputQueue = nullptr;

void consoleTransportBegin() {
  if (!consoleOutputQueue)
    consoleOutputQueue = xQueueCreate(32, sizeof(ConsoleQueueLine));
}

void consoleQueueText(const String &message) {
  if (!consoleOutputQueue) return;
  ConsoleQueueLine line = {};
  strlcpy(line.text, message.c_str(), sizeof(line.text));
  // Diagnostics must never block an HTTP/AsyncTCP callback. If a slow or
  // disconnected browser fills the bounded queue, discard the oldest line.
  if (xQueueSend(consoleOutputQueue, &line, 0) != pdTRUE) {
    ConsoleQueueLine discarded;
    xQueueReceive(consoleOutputQueue, &discarded, 0);
    xQueueSend(consoleOutputQueue, &line, 0);
  }
}

void consoleTransportLoop() {
  if (!consoleOutputQueue || diagNose != 1 || ws.count() == 0 ||
      !ws.availableForWriteAll()) return;
  ConsoleQueueLine line;
  for (uint8_t sent = 0; sent < 4 &&
       xQueueReceive(consoleOutputQueue, &line, 0) == pdTRUE; ++sent) {
    ws.textAll(line.text);
  }
}

  // function to
void consoleOut(String toLog) {
  diagnosticsAppend(toLog);
  if( diagNose == 0 ) return;
  if (diagNose == 2 )
  {
      Serial.println(toLog);
  } else {
      consoleQueueText(toLog);
  }

}
