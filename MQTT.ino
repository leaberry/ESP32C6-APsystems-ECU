bool mqttConnect() {
  if (MQTT_Client.connected()) return true;
  espClient.handshaking = true;
  bool connected = MQTT_Client.connect(getChipId(false).c_str(), Mqtt_Username, Mqtt_Password);
  espClient.handshaking = false;
  if (!connected) {
    Update_Log(3, "failed");
    consoleOut(F("mqtt connection failed"));
    return false;
  }
  if (Mqtt_Format != 5) {
    String input = getChipId(false) + "/in";
    if (!MQTT_Client.subscribe(input.c_str())) {
      MQTT_Client.disconnect();
      Update_Log(3, "subscription failed");
      return false;
    }
    consoleOut("subscribed to " + input);
  }
  Update_Log(3, "connected");
  return true;
}

void MQTT_Receive_Callback(char *topic, byte *payload, unsigned int length)
{
   
//    String Payload = "";     // convert the payload to a String...
//    for (int i = 0; i < length; i++)
//    {
//        Payload += (char)payload[i]; // convert to char, needed???
//    }
    
   // ws.textAll("mqtt received " + Payload);

    JsonDocument doc;       // We use json library to parse the payload                         
   //  The function deserializeJson() parses a JSON input and puts the result in a JsonDocument.
   // DeserializationError error = deserializeJson(doc, Payload); // Deserialize the JSON document
    DeserializationError error = deserializeJson(doc, payload, length); // Deserialize the JSON document
    if (error)            // Test if parsing succeeds.
    {
       consoleOut("mqtt no valid json ");
        return;
    } 
    consoleOut("Deserialized JSON:");
    serializeJson(doc, Serial);     // Print in one line
    Serial.println();
    // We check the kind of command format received with MQTT
      // if( doc["throttle"] != 0 )
    //if(doc.containsKey("throttle"))
    if (!doc["throttle"].isNull())
    {
       if (!doc["throttle"].is<int>() || !doc["val"].is<int>()) {
         consoleOut("invalid throttle command, skipping");
         return;
       }
       int invert = doc["throttle"].as<int>(); 
       int throtVal = doc["val"].as<int>(); 
       String term = "mqtt got message {\"throttle\":" + String(invert) + ",\"val\":" + String(throtVal) + "}";
       consoleOut(term);
      if(invert >= inverterCount || invert < 0 || throtVal > 700 || throtVal < 20 )
         {
         consoleOut("invalid value(s), skipping");
         return; 
         }
      if (!inverterSupportsThrottle(invert)) {
        consoleOut("output limiting is not supported for this inverter");
        return;
      }
      if (!operations.submit(Job::Limit, invert, throtVal)) consoleOut("ECU busy");
    }  

    if (!doc["poll"].isNull())
    {
      //now we have a payload like {"poll",1} 
        if (!doc["poll"].is<int>()) return;
        int inv = doc["poll"].as<int>(); 
        consoleOut( "got message {\"poll\":" + String(inv) + "}" );

        if(!Polling)
        {
             
            //ws.textAll( "found {\"poll\" " + String(inv) + "}\"" );
            
            if (inv != 99 && (inv < 0 || inv >= inverterCount)) return;
            if (!(inv == 99 ? operations.submit(Job::PollAll) : operations.submit(Job::Poll, inv)))
              consoleOut("ECU busy");
        }
        else
        {
          consoleOut("polling = automatic, skipping");
        }
        consoleOut("nothing familiair found in mqtt");
    }
}
