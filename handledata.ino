static uint8_t inverterPhysicalPanelCount(uint8_t inverter) {
  return inverter < YC600_MAX_NUMBER_OF_INVERTERS && (Inv_Prop[inverter].invType == 1 || Inv_Prop[inverter].invType == 3) ? 4 : 2;
}

static String ecuApiTime(time_t value) {
  if (!timeRetrieved || value == 0) return String();
  char text[24];
  snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d",
           ecuYear(value), ecuMonth(value), ecuDay(value), ecuHour(value), ecuMinute(value), ecuSecond(value));
  return String(text);
}

void handleDataRequests(AsyncWebServerRequest *request) 

  {
  //consoleOut"handleDataRequest");
  consoleOut("handleDataRequest the request is");
  consoleOut(String(requestUrl));
  if( request->hasArg("Power") )
    {
     consoleOut("found POWER");  
     int i = atoi(request->arg("inv").c_str()) ;
     AsyncResponseStream *response = request->beginResponseStream("application/json");
     JsonDocument root;
     root["encrypted"] = apsInverterUsesEncryption(i);
     root["name"] = Inv_Prop[i].invLocation;
     root["serial"] = Inv_Prop[i].invSerial;
     root["polled"] = polled[i];
     root["firmware"] = Inv_Data[i].firmwareVersion;
     root["today_wh"] = energyTodayWhFor(i);
     root["lifetime_wh"] = energyLifetimeWhFor(i);
     root["current_hour_wh"] = timeRetrieved ? energyHourWhFor(i, ecuHour(ecuNow())) : 0;
     root["power_total"] = polled[i] ? round1(Inv_Data[i].pw_total) : 0;
     root["panel_count"] = inverterPhysicalPanelCount(i);
     root["last_success"] = ecuApiTime(inverterLastPollSuccess[i]);
     if(Inv_Data[i].en_total > 0) { // only possible when was polled this day
        root["eN"] = round2(Inv_Data[i].en_total/(float)1000); // rounded
     } else {
        root["eN"] = "n/a" ;
     }
    //now populate the powervalues in an array "p":[p0, p1, p2, p3]
     for(int z = 0; z < 4; z++ ) 
        {
            //is the panel connected? if not put n/e
            if( ! Inv_Prop[i].conPanels[z] ) { root["p"][z] = "n/e";  }  
            // so the panel is connected, is the inverter polled?
            else if (polled[i]) 
            {
                //polled, we put a value
                  root["p"][z] = round1(Inv_Data[i].power[z]) ;
            }   else {
                // not polled, we put n/a
                  root["p"][z] = "n/a";
            }
        }

      serializeJson(root, * response);
      request->send(response);
      return; 
    } else

      if( request->hasArg("General") )
    { 
    consoleOut("found General");
    char temp[15]={0};
    uint8_t remote = 0;
    if(checkRemote( request->client()->remoteIP().toString()) ) remote = 1; // for the menu link
    uint8_t night = 0; 
    if(!dayTime) { night = 1; }
    
    AsyncResponseStream *response = request->beginResponseStream("application/json");
    JsonDocument root; //(160);
    //JsonObject root = doc.to<JsonObject>();
    root["cnt"] = inverterCount;
    root["retired_wh"] = energyRetiredWh();
    root["retired_today_wh"] = retiredToday;
    root["fleet_name"] = fleetName;
    root["rm"] = remote;
    root["st"] = zigbeeUp;
    root["sl"] = night;
    root["polling"] = Polling;
    root["poll_interval"] = pollIntervalSeconds;
    root["daylight_polling"] = daylightPolling;
    root["time_valid"] = timeRetrieved;
    root["location_valid"] = locationConfigured;
    char localTime[24] = "unavailable";
    const time_t current = ecuNow();
    if (timeRetrieved) snprintf(localTime, sizeof(localTime), "%04d-%02d-%02d %02d:%02d",
                                ecuYear(current), ecuMonth(current), ecuDay(current),
                                ecuHour(current), ecuMinute(current));
    root["local_time"] = localTime;
    root["timezone"] = timeZoneId;
    root["utc_offset_minutes"] = currentUtcOffsetMinutes;
    root["last_poll_success"] = ecuApiTime(pollingLastSuccessfulEpoch());
    root["next_poll"] = ecuApiTime(pollingNextEpoch());
    root["poll_in_progress"] = pollingRoundInProgress();
    root["night_mode"] = pollingNightModeActive();
    root["next_sunrise"] = ecuApiTime(pollingNextResumeEpoch());
    serializeJson(root, * response);
    request->send(response);
    return;
    } else 
// the get.Data request, send by detailspage    
    if(request->hasArg("Inverter"))  // this is the get.Data
    { 
    consoleOut("found Inverter");
    // this is used by the detailspage and for http requests      
    // set the array into a json object
    AsyncResponseStream *response = request->beginResponseStream("application/json");
    JsonDocument doc;  // size was 768
    JsonObject root = doc.to<JsonObject>();
    int i;
    i = request->arg("Inverter").toInt();
    if( i < inverterCount) { // check that this is a valid value
      root["inv"] = i;
      root["name"] = Inv_Prop[i].invLocation;
      root["polled"] = polled[i];
      root["type"] = Inv_Prop[i].invType;
      root["serial"] = Inv_Prop[i].invSerial;
      root["sid"] = Inv_Prop[i].invID;
      root["encrypted"] = apsInverterUsesEncryption(i);
      root["firmware"] = Inv_Data[i].firmwareVersion;
      root["model_code"] = Inv_Data[i].modelCode;
      root["today_wh"] = energyTodayWhFor(i);
      root["lifetime_wh"] = energyLifetimeWhFor(i);
      root["freq"] = round1(Inv_Data[i].freq);
      root["temp"] = round1(Inv_Data[i].heath);
      root["acv"] = round1(Inv_Data[i].acv);
      root["phase_count"] = Inv_Prop[i].invType == 3 ? 3 : 1;
      root["throttle_supported"] = inverterSupportsThrottle(i);
      if (Inv_Prop[i].invType == 3) {
        root["ac_voltage_reference"] = "unverified";
        root["ac_phase_order"] = "unverified";
        root["acv0"] = round1(Inv_Data[i].acv);
        root["acv1"] = round1(Inv_Data[i].acvL2);
        root["acv2"] = round1(Inv_Data[i].acvL3);
      }
      root["sq"] = round1(Inv_Data[i].sigQ);
      root["radio_lqi"] = Inv_Data[i].radioLqi;
      root["radio_rssi_dbm"] = Inv_Data[i].radioRssi;
      root["radio_valid"] = Inv_Data[i].radioMetricsValid;
      root["pw_total"] = round1(Inv_Data[i].pw_total);
      root["en_total"] = round2(Inv_Data[i].en_total/(float)1000); // rounded
      root["pwMax"] = desiredThrottle[i];
      root["panel_count"] = inverterPhysicalPanelCount(i);
      root["last_success"] = ecuApiTime(inverterLastPollSuccess[i]);
      JsonObject dailyStats = root["daily_stats"].to<JsonObject>();
      energyPopulateDailyStatsJson(dailyStats, i);
      //if(Inv_Prop[i].throttled == true) root["throttled"] = 1; else root["throttled"] = 0;
      
      for(int z = 0; z < 4; z++ ) 
      {
         if(Inv_Prop[i].conPanels[z]) // is this panel connected?
         {
              root["dcv"][z] = round1(Inv_Data[i].dcv[z]);
              root["dcc"][z] = round1(Inv_Data[i].dcc[z]);
              root["pow"][z] = round1(Inv_Data[i].power[z]);
              root["en"][z] = round2(en_saved[i][z]); //rounded
         }   else {
              root["dcv"][z] = "n/e";
              root["dcc"][z] = "n/e";
              root["pow"][z] = "n/e";
              root["en"][z] = "n/e";
         }
     }
     serializeJson(root, * response);
     request->send(response);
     } else {
       String term = "unknown inverter " + String(i);
       request->send(200, "text/plain", term);
     }
    return;
    }
    else if (request->hasArg("Energy")) {
      int i = request->arg("Energy").toInt();
      if (i < 0 || i >= inverterCount) {
        request->send(404, "text/plain", "unknown inverter");
        return;
      }
      AsyncResponseStream *response = request->beginResponseStream("application/json");
      JsonDocument root;
      root["inverter"] = i;
      root["date"] = energyDateKey;
      root["today_wh"] = energyTodayWhFor(i);
      root["lifetime_wh"] = energyLifetimeWhFor(i);
      for (uint8_t h = 0; h < 24; ++h) root["hourly_wh"][h] = energyHourWhFor(i, h);
      serializeJson(root, *response);
      request->send(response);
      return;
    }
    // if we are here no maching request was found
       String term = "invalid request";
       request->send(200, "text/plain", term);
 }    
