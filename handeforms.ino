bool handleForms(AsyncWebServerRequest *request)
{
     //every form submission is handled here
     // we find out which form with a parameter present 
     String serverUrl = request->url().c_str();
     Serial.println("serverUrl = " + serverUrl); // this is /submitform 

     // Polling/access and time/location now use validated POST handlers.
     if(request->hasParam("mqtAdres")) {
        const char *mqttParams[] = {"mqtPort", "mqtoutTopic", "mqtUser",
                                    "mqtPas", "mqidx", "fm"};
        for (const char *name : mqttParams) if (!request->hasParam(name)) {
          request->send(400, "text/plain", "Incomplete MQTT settings");
          return false;
        }
        // form mosquitto received
  strlcpy(Mqtt_Broker, request->getParam("mqtAdres")->value().c_str(), sizeof(Mqtt_Broker));
  strlcpy(Mqtt_Port, request->getParam("mqtPort")->value().c_str(), sizeof(Mqtt_Port));
  strlcpy(Mqtt_outTopic, request->getParam("mqtoutTopic")->value().c_str(), sizeof(Mqtt_outTopic));
  strlcpy(Mqtt_Username, request->getParam("mqtUser")->value().c_str(), sizeof(Mqtt_Username));
  String submittedMqttPassword = request->getParam("mqtPas")->value();
  if (!submittedMqttPassword.isEmpty())
    strlcpy(Mqtt_Password, submittedMqttPassword.c_str(), sizeof(Mqtt_Password));
  //strcpy( Mqtt_Clientid, request->getParam("mqtCi")     ->value().c_str() );  
  Mqtt_stateIDX = request->arg("mqidx").toInt(); //values are 0 1 2
  Mqtt_Format = request->arg("fm").toInt(); //values are 0 1 2 3 4 5
        if (!mqttConfigsave()) {
          file_open_for_read("/mqttconfig.json");
          request->send(500, "text/plain", "Could not store MQTT settings.");
          return false;
        }
        mqttChanged = true; // reconnect with these settings
        return true;
  } else
// the request is something like pMax=200 MPW=0 
  if(request->hasParam("pMax")) // name of the hidden input
  {    // because of the hidden input named maxPower we know we received the setPower form 
      Serial.println("found pMax");
      // check that the form has the right params ( should be pMax and MPW)
      int params = request->params();
      Serial.print("Number of params: ");
      Serial.println(params);   
      for (int i = 0; i < params; i++) {
        const AsyncWebParameter* p = request->getParam(i);
        Serial.print("Param name: ");
        Serial.println(p->name());
        Serial.print("Param value: ");
        Serial.println(p->value());
      }
       
       if (!request->hasParam("INV")) {
         request->send(400, "text/plain", "Missing inverter index");
         return false;
       }
       int Inv = request->arg("INV").toInt();
       int throttle = request->getParam("pMax")->value().toInt();
       if (Inv < 0 || Inv >= inverterCount || throttle < 20 || throttle > 500) {
         request->send(400, "text/plain", "Invalid inverter or throttle value");
         return false;
       }
       Serial.println("the form is for inverter " + String(Inv));
       
       if (!inverterSupportsThrottle(Inv)) {
         request->send(400, "text/plain", "Output limiting is not supported for this inverter model");
         return false;
       }
       if (!operations.submit(Job::Limit, Inv, throttle)) {
         request->send(409, "text/plain", "ECU busy");
         return false;
       }
          String toReturn = "/inverter-details?inv=" + String(Inv);
          strlcpy(requestUrl, toReturn.c_str(), sizeof(requestUrl));
          Serial.println("requestUrl = " + String(requestUrl));
          return true;

  }

     // if we are here something was wrong, no parameters found
     request->send(200, "text/html", "no valid form found");
     return false;
}
