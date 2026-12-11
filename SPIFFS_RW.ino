#include <esp_partition.h>
#include "STORAGE_BOOT.h"

bool mountStorage() {
  if (SPIFFS.begin(false)) return true;
  auto partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
      ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  if (!partition || !blankStorage(partition->size, [partition](size_t offset, uint8_t *data, size_t n) {
    return esp_partition_read(partition, offset, data, n) == ESP_OK;
  })) {
    Serial.println("Storage unavailable. Preserve the flash image before attempting recovery.");
    return false;
  }
  // A merged first-install image leaves this entire partition erased.
  return SPIFFS.format() && SPIFFS.begin(false);
}

bool SPIFFS_read() {
  if (!mountStorage() || !finishConfigSave()) return false;
  for (int i = 0; i < 9; ++i)
    if (!recoverFile("/Inv_Prop" + String(i) + ".str")) return false;
  return recoverFile("/basisconfig.json") && recoverFile("/wificonfig.json") &&
         recoverFile("/mqttconfig.json") && settingsRestoreBoot() &&
         ecuIdentityRecoverConfig() && file_open_for_read("/wificonfig.json") &&
         file_open_for_read("/basisconfig.json") && file_open_for_read("/mqttconfig.json");
}  

bool writeStruct(String path, int slot) {
  return replaceBytes(path, (const uint8_t *)&Inv_Prop[slot], sizeof(inverters));
}

bool leesStruct(String whichfile) {
      // Recover an interrupted pairing file replacement before loading settings.
      if (!SPIFFS.exists(whichfile) && SPIFFS.exists(whichfile + ".pair-old"))
        SPIFFS.rename(whichfile + ".pair-old", whichfile);
      Serial.println("leesStruct whichfile = " + whichfile);
      if (!SPIFFS.exists(whichfile)) {
         Serial.print(F("Failed to open for read")); Serial.println(whichfile);
         return false;           
      } 
      // the file exists so we can open it for read
      File configFile = SPIFFS.open(whichfile, "r");
      int ivn = whichfile.substring(9,10).toInt();

      Serial.print(F( "leesStruct ivn = ")); Serial.println(String(ivn) );  
      Serial.print(F("reading ")); Serial.println(whichfile);
      inverters loaded;
      bool complete = configFile && configFile.size() == sizeof(loaded) &&
          configFile.read((uint8_t *)&loaded, sizeof(loaded)) == sizeof(loaded);
      configFile.close();
      if (!complete) return false;
      // Untagged legacy padding is not a saved transport override.
      loaded.transportMode = apsStoredTransportMode(loaded.transportMode, loaded.transportTag);
      loaded.transportTag = APS_TRANSPORT_TAG;
      Inv_Prop[ivn] = loaded;
      return true;
 }



// **************************************************************************** 
//                      de gegevens opslaan in SPIFFS                         *  
// ****************************************************************************
void wifiConfigDocument(JsonDocument &doc) {
    JsonObject json = doc.to<JsonObject>();   
    //json["ip"] = static_ip;
    json["pswd"] = pswd;
    json["longi"] = longi;
    json["lati"] = lati;
    
    json["gmtOffset"] = gmtOffset;
    json["zomerTijd"] = zomerTijd;
    json["timeZoneId"] = timeZoneId;
    json["ntpServer"] = ntpServerSetting();
    json["daylightPolling"] = daylightPolling;
    json["locationConfigured"] = locationConfigured;
    json["securityLevel"] = securityLevel;
}

bool wifiConfigsave() {
    JsonDocument doc;
    wifiConfigDocument(doc);
    return replaceJson("/wificonfig.json", doc);
}


void basisConfigDocument(JsonDocument &doc) {
    JsonObject json = doc.to<JsonObject>();
    json["ECU_ID"] = ECU_ID;
    json["fleetName"] = fleetName;
    json["userPwd"] = userPwd;
    json["inverterCount"] = inverterCount;
    json["Polling"] = Polling;
    json["pollOffset"] = pollOffset;
    json["pollIntervalSeconds"] = pollIntervalSeconds;
    json["sunspecEnabled"] = sunspecEnabled;
    json["flightRecorderEnabled"] = flightRecorderEnabled;
    json["schemaVersion"] = 3;
}

bool basisConfigsave() {
    JsonDocument doc;
    basisConfigDocument(doc);
    return replaceJson("/basisconfig.json", doc);
}

void mqttConfigDocument(JsonDocument &doc) {
    JsonObject json = doc.to<JsonObject>();
// 
//    json["Mqtt_Enabled"] = Mqtt_Enabled;
    json["Mqtt_Broker"] = Mqtt_Broker;
    json["Mqtt_Port"] = Mqtt_Port;    
    json["Mqtt_stateIDX"]       = Mqtt_stateIDX;  
    //json["Mqtt_inTopic"] = Mqtt_inTopic;
    json["Mqtt_outTopic"] = Mqtt_outTopic;
    json["Mqtt_Username"] = Mqtt_Username;
    json["Mqtt_Password"] = Mqtt_Password;
//    json["Mqtt_Idx"] = Mqtt_Idx;
    json["haEnabled"] = haEnabled;
    json["haConfigured"] = haConfigured;
    json["haDiscoveryPrefix"] = haDiscoveryPrefix;
    json["Mqtt_savedFormat"] = Mqtt_Format ? Mqtt_Format : Mqtt_savedFormat;
    json["Mqtt_Format"] = Mqtt_Format;    
}

bool mqttConfigsave() {
    JsonDocument doc;
    mqttConfigDocument(doc);
    return replaceJson("/mqttconfig.json", doc);
}


bool file_open_for_read(const char* bestand) 
{
      //DebugPrint("we are in file_open_for_read, bestand = "); //DebugPrintln(bestand); 
        JsonDocument doc;
        if (SPIFFS.exists(bestand)) {
          File configFile = SPIFFS.open(bestand, "r");
          bool valid = configFile && !deserializeJson(doc, configFile) && doc.is<JsonObject>();
          configFile.close();
          if (!valid) {
            Serial.println("Unreadable configuration. Restore a known good copy.");
            return false;
          }
        }
            if (strcmp(bestand, "/wificonfig.json") == 0) {
                      const char *server = doc["ntpServer"] | "pool.ntp.org";
                      ntpSetServer(validNtpServer(server) ? server : "pool.ntp.org");
                      //strcpy(static_ip, doc["ip"] | "000.000.000.000");
                      strlcpy(pswd, doc["pswd"] | "0000", sizeof(pswd));
                      longi = doc["longi"] | 0.0;
                      lati = doc["lati"] | 0.0;
                      strlcpy(gmtOffset, doc["gmtOffset"] | "0", sizeof(gmtOffset));
                      zomerTijd = doc["zomerTijd"] | false;
                      const char *storedZone = doc["timeZoneId"] | "";
                      if (storedZone[0]) {
                        strlcpy(timeZoneId, storedZone, sizeof(timeZoneId));
                      } else if (doc["gmtOffset"].isNull()) {
                        strlcpy(timeZoneId, "UTC", sizeof(timeZoneId));
                      } else {
                        // Migrate the common legacy offsets. The old DST code
                        // used European transition dates for every location.
                        int oldOffset = atoi(gmtOffset);
                        if (oldOffset == -420 && zomerTijd)
                          strlcpy(timeZoneId, "America/Denver", sizeof(timeZoneId));
                        else if (oldOffset == -480 && zomerTijd)
                          strlcpy(timeZoneId, "America/Los_Angeles", sizeof(timeZoneId));
                        else if (oldOffset == -360 && zomerTijd)
                          strlcpy(timeZoneId, "America/Chicago", sizeof(timeZoneId));
                        else if (oldOffset == -300 && zomerTijd)
                          strlcpy(timeZoneId, "America/New_York", sizeof(timeZoneId));
                        else
                          strlcpy(timeZoneId, "Custom", sizeof(timeZoneId));
                      }
                      daylightPolling = doc["daylightPolling"] | true;
                      locationConfigured = doc["locationConfigured"] |
                          (!doc["lati"].isNull() && !doc["longi"].isNull());
                      securityLevel = doc["securityLevel"] | 6;
            }

            if ( strcmp(bestand, "/basisconfig.json") == 0) {
                    strlcpy(ECU_ID, doc["ECU_ID"] | "D8A3011B9780", sizeof(ECU_ID));
                    strlcpy(fleetName, doc["fleetName"] | "APsystems Fleet", sizeof(fleetName));
                    strlcpy(userPwd, doc["userPwd"] | "1111", sizeof(userPwd));
                    pollOffset = doc["pollOffset"] | 0;
                    pollIntervalSeconds = doc["pollIntervalSeconds"] | 300U;
                    sunspecEnabled = doc["sunspecEnabled"] | true;
                    // Persistent diagnostics are deliberately opt-in. A
                    // missing key also disables the recorder after upgrade.
                    flightRecorderEnabled = doc["flightRecorderEnabled"] | false;
                    // Schema 1 defaulted automatic polling off. Migrate every
                    // existing installation to the new enabled default once;
                    // subsequent saves preserve an intentional user choice.
                    uint8_t schemaVersion = doc["schemaVersion"] | 0;
                    Polling = schemaVersion < 2 ? true : (doc["Polling"] | true);
              }            

            if ( strcmp(bestand, "/mqttconfig.json") == 0) {
                     strlcpy(Mqtt_Broker, doc["Mqtt_Broker"] | "192.168.0.100", sizeof(Mqtt_Broker));
                     strlcpy(Mqtt_Port, doc["Mqtt_Port"] | "1883", sizeof(Mqtt_Port));
                     strlcpy(Mqtt_outTopic, doc["Mqtt_outTopic"] | "domoticz/in", sizeof(Mqtt_outTopic));
                     strlcpy(Mqtt_Username, doc["Mqtt_Username"] | "n/a", sizeof(Mqtt_Username));
                     strlcpy(Mqtt_Password, doc["Mqtt_Password"] | "n/a", sizeof(Mqtt_Password));
                     haEnabled = doc["haEnabled"] | false;
                     haConfigured = doc["haConfigured"] | haEnabled;
                     const char *prefix = doc["haDiscoveryPrefix"] | "homeassistant";
                     if (!haPrefixValid(prefix)) { prefix="homeassistant"; haEnabled=false; }
                     strlcpy(haDiscoveryPrefix,prefix,sizeof(haDiscoveryPrefix));
                     Mqtt_Format = doc["Mqtt_Format"] | 0;
                     Mqtt_savedFormat = doc["Mqtt_savedFormat"] | (Mqtt_Format ? Mqtt_Format : 1);
                     if (Mqtt_savedFormat < 1 || Mqtt_savedFormat > 5) Mqtt_savedFormat = 1;
                     Mqtt_stateIDX = doc["Mqtt_stateIDX"] | 123;
            }
             return true;
} 


void printStruct( String bestand ) {
//input String bestand = "/Inv_Prop" + String(x) + ".str";
      //String bestand = bestand + String(i) + ".str"
      //leesStruct(bestand); is done at boottime
      int ivn = bestand.substring(9,10).toInt();
      Serial.println("Inv_Prop[" + String(ivn) + "].invLocation = " + String(Inv_Prop[ivn].invLocation));     
      Serial.println("Inv_Prop[" + String(ivn) + "].invSerial = " + String(Inv_Prop[ivn].invSerial));
      Serial.println("Inv_Prop[" + String(ivn) + "].invID = " + String(Inv_Prop[ivn].invID)); 
      Serial.println("Inv_Prop[" + String(ivn) + "].invType = " + String(Inv_Prop[ivn].invType));
      Serial.println("Inv_Prop[" + String(ivn) + "].invIdx = " + String(Inv_Prop[ivn].invIdx));
      Serial.println("Inv_Prop[" + String(ivn) + "].conPanels = " + String(Inv_Prop[ivn].conPanels[0])  + String(Inv_Prop[ivn].conPanels[1]) + String(Inv_Prop[ivn].conPanels[2]) + String(Inv_Prop[ivn].conPanels[3]));      
      //Serial.println("Inv_Prop[" + String(ivn) + "].throttled = " + String(Inv_Prop[ivn].throttled));
      //Serial.println("Inv_Prop[" + String(ivn) + "].maxPower = " + String(Inv_Prop[ivn].maxPower));
      Serial.println("");
      Serial.println("****************************************");
      
}
