#include "AAA_INCLUDES.h"
void setup() {
  Serial.begin(115200);
  ecuTimeBegin();
  Serial.println(F("ESP32-C6 native APsystems radio (no ZBOSS/CC253x)"));
  Serial.println(apsCryptoSelfTest() ? F("APsystems AES self-test: PASS")
                                     : F("APsystems AES self-test: FAILED"));
  systemTemperatureBegin();

  // ESP32-C6 has one shared 2.4 GHz RF path. The native-radio build must
  // enable Wi-Fi/802.15.4 arbitration before either radio stack is used.
  esp_err_t coexistResult = esp_coex_wifi_i154_enable();
  Serial.println("Wi-Fi/802.15.4 coexistence: " +
                 String(esp_err_to_name(coexistResult)));

  pinMode(knop, INPUT_PULLUP); // de knop
  pinMode(led_onb, OUTPUT); // onboard led
  pinMode(4, OUTPUT); //
  digitalWrite(4, LOW); //

   ledblink(1, 800);

   attachInterrupt(digitalPinToInterrupt(knop), isr, FALLING);

  if (!SPIFFS_read() || !settingsBootReady()) {
    Serial.println(F("Configuration unavailable or restore incomplete; reset to retry. Radios remain off."));
    while (true) delay(1000);
  }
  if (!settingsHasRestoredIdentity()) ecuIdentityBegin(); // Persist a default/unpaired ID before any radio or web startup.
  pollDiagnosticsBegin();
  flightRecorderBegin();
  pairAuditBeginStorage();
  qt2CaptureBegin();
  inverterCount = readInverterfiles();
  preferences.begin(POWER_LIMIT_NAMESPACE, false); //open preferences for r/w

   for(int z=0; z < 9; z++)
   {
    String key = "maxPwr" + String(z);
    desiredThrottle[z] = loadSlotLimit(preferences, key.c_str(), Inv_Prop[z].invSerial);
    Serial.print("preferences key " + key);
    Serial.println(" = " + String(desiredThrottle[z], 0));
   }
   String key = "req";
   preferences.getString(key.c_str(), requestUrl, sizeof(requestUrl) );
   Serial.println("requestUrl = " + String(requestUrl));
  preferences.end();

  antennaBegin(); // Apply RF switch selection before either radio starts.
  StateLock startup(stateMutex);
  start_wifi(); // start wifi and server

  Serial.println("\ninverterCount = " + String(inverterCount));
  pollSchedulerBegin();
  printInverters(); // show all the inverter files

  getTijd(); // retrieve time from the timeserver
  energyHistoryBegin();
  graphBegin();
  haBegin();
  // Do not accept Modbus clients until inverter configuration and persistent
  // counters are loaded. Starting the listener earlier briefly exported a
  // syntactically valid zero lifetime counter during every reboot.
  sunspecBegin();
  Update_Log(1, "boot up");

  espClient.setConnectionTimeout(2000);
  MQTT_Client.setSocketTimeout(2);
  MQTT_Client.setKeepAlive(150);
  MQTT_Client.setServer(Mqtt_Broker, atoi(Mqtt_Port));
  MQTT_Client.setBufferSize(640);
  MQTT_Client.setCallback ( MQTT_Receive_Callback ) ;

  initWebSocket();

  Serial.println(F("booted up, checking coordinator"));
  Serial.println(WiFi.localIP());

  delay(1000);
  ledblink(3,500);

  Update_Log(1,"healthcheck");
  healthCheck(); // check the state of the zigbee system and if oke then poll the inverters
  if(zigbeeUp == 1) {
        Update_Log(2,"running");
          if(Polling)
          {
            pollSchedulerRequest(false);
          }
     }

  resetCounter = 0;
  eventSend(0);

} // end setup()

void loop() {
  if (identityRestartPending) {
    delay(1000);
    ESP.restart();
    return;
  }
  ecuTimeLoop(); // Apply DST and update solar windows before day/night decisions.

#ifdef TEST
 dayTime = true;
#endif

   const time_t currentTime = ecuNow();
   if(!daylightPolling || !timeRetrieved || !locationConfigured ||
      (currentTime > switchonTime && currentTime < switchoffTime))
    {
          if(!dayTime)
          {
             dayTime = true;
             Update_Log(1, "woke up");
             consoleOut("woke-up");
             StateLock lock(stateMutex);
             resetValues(true, true);
             eventSend(1);
            }
    } else {
         if(dayTime)
         {
            dayTime = false;
            Update_Log(1, "nightmode");
            consoleOut("nightmode");
            StateLock lock(stateMutex);
            resetValues(false, true); // Keep accumulated energy overnight.
            eventSend(0);
            midnightFlag = 250; // triggers the reset values and mqtt null message at midnight

         }
    }

#ifndef TEST
   unsigned long nu = millis() + 1000UL*120; // 2 minutes later //
   if (nu - lastCheck >= 1000UL * 600) // =10min
   {
   Serial.println("600 secs passed, healthcheck" + String(millis()) );
         lastCheck += 1000UL * 600;
         healthCheck();
   }

  if (ecuDay(currentTime) != datum && ecuHour(currentTime) > 2) // if date overflew and later then 2
  {
          getTijd(); // retrieve time and recalculate the switch times
  }
 #endif
       haLoop();
       if (Mqtt_Format) {
         StateLock lock(stateMutex);
         MQTT_Client.loop();
       }

  if(ecuHour(currentTime) == 0 && !operations.busy() && timeRetrieved && midnightFlag == 250)
  {
      if(ecuSecond(currentTime) > 0 )
      {
        StateLock lock(stateMutex);
        resetValues(true, true);
        Update_Log(1, "values wipe");
        midnightFlag = 0; // to prevent repetition
        eventSend(2);
       }
  }

  { StateLock lock(stateMutex); energyHistoryLoop(); }
  graphLoop();
  systemTemperatureLoop();
  flightRecorderLoop();
  qt2CaptureLoop();

  {
    StateLock lock(stateMutex);
    dispatchCommands(lock);
    maintenanceLoop();
    if (!operations.busy() && !actionFlag) pollSchedulerLoop(lock);
    ssPublishSnapshot(false);
    if (Mqtt_Format && !operations.busy())
      legacyOutbox.drain(MQTT_Client, mqttConnect, millis(), pollingRoundInProgress());
  }

   consoleTransportLoop();
   static uint32_t lastWebSocketCleanupMs = 0;
   if ((uint32_t)(millis() - lastWebSocketCleanupMs) >= 5000UL) {
     lastWebSocketCleanupMs = millis();
     ws.cleanupClients();
   }
   yield(); // to avoid wdt resets

  if(Serial.available()) {
       StateLock lock(stateMutex);
       handle_Serial();
   }

}
