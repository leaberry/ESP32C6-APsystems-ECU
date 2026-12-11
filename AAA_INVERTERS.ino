int conflictingInverter(const char *serial, int target, int count) {
  for (int slot = 0; slot < count; ++slot)
    if (slot != target && !strcmp(Inv_Prop[slot].invSerial, serial)) return slot;
  return -1;
}

void handleInverterconfig(AsyncWebServerRequest *request)
{
  RosterEdit edit;
  if (!edit.acquired) {
    request->send(409, "text/plain", "ECU busy. Retry the inverter change shortly.");
    return;
  }

  // form action = handleInverterconfig
  // we only collect the data for this specific inverter
  // collect the serverarguments
   int requestedIndex = -1;
   if (!inverterRequestIndex(request, "inv", true, requestedIndex)) {
     request->send(400, "text/plain", "Missing or invalid inverter index");
     return;
   }
   const int iKeuze = requestedIndex;
   if (iKeuze < 0 || iKeuze >= YC600_MAX_NUMBER_OF_INVERTERS ||
       !request->hasParam("il") || !request->hasParam("iv") ||
       !request->hasParam("invt") || !request->hasParam("mqidx") ||
       !request->hasParam("cal")) {
     request->send(400, "text/plain", "Invalid or incomplete inverter settings");
     return;
   }
   String submittedSerial = request->arg("iv");
   if (submittedSerial.length() != 12) {
     request->send(400, "text/plain", "Inverter serial number must contain 12 digits");
     return;
   }
   for (size_t i = 0; i < submittedSerial.length(); ++i) {
     if (!isdigit((unsigned char)submittedSerial[i])) {
       request->send(400, "text/plain", "Inverter serial number must contain only digits");
       return;
     }
   }
   int conflict = conflictingInverter(submittedSerial.c_str(), requestedIndex, inverterCount);
   if (conflict >= 0) {
     request->send(409, "text/plain", "Serial number already belongs to inverter " + String(conflict + 1));
     return;
   }
   const inverters previousProperties = Inv_Prop[iKeuze];
   inverters candidate = previousProperties;
   strlcpy(candidate.invLocation, request->arg("il").c_str(),
           sizeof(candidate.invLocation));
   // Editing the same inverter must retain its verified communication mode.
   if (strcmp(candidate.invSerial, submittedSerial.c_str())) {
     candidate.transportMode = APS_TRANSPORT_AUTO;
     candidate.transportTag = 0;
     strlcpy(candidate.invID, "0000", sizeof(candidate.invID));
   }
   strlcpy(candidate.invSerial, submittedSerial.c_str(),
           sizeof(candidate.invSerial));
   candidate.invType = constrain(request->arg("invt").toInt(), 0, 3);
   candidate.invIdx = constrain(request->arg("mqidx").toInt(), 0, 65535);
   candidate.calib = constrain(request->arg("cal").toInt(), -15, 15);

   const int inputs = candidate.invType == 1 || candidate.invType == 3 ? 4 : 2;
   for (int panel = 0; panel < 4; ++panel)
     candidate.conPanels[panel] = panel < inputs && request->hasParam("pan" + String(panel + 1));
   bool newOwner = iKeuze == inverterCount || strcmp(candidate.invSerial, previousProperties.invSerial);
   if (newOwner && (!energyBindHistory() ||
       !detachSlotLimit(iKeuze, iKeuze == inverterCount ? nullptr : previousProperties.invSerial))) {
     request->send(500, "text/plain", "Cannot preserve history or saved limits. Check storage.");
     return;
   }
   const String path = "/Inv_Prop" + String(iKeuze) + ".str";
   if (!replaceBytes(path, (const uint8_t *)&candidate, sizeof(candidate))) {
     request->send(500, "text/plain", "Could not save inverter settings.");
     return;
   }
   if (newOwner) {
     if (iKeuze < inverterCount) energyRetireSlot(iKeuze);
     Inv_Data[iKeuze] = inverterdata{};
     inverterLastPollSuccess[iKeuze] = 0;
     t_saved[iKeuze] = 0;
     polled[iKeuze] = false;
     desiredThrottle[iKeuze] = -1;
     Preferences stored;
     if (stored.begin(POWER_LIMIT_NAMESPACE, true)) {
       desiredThrottle[iKeuze] = stored.getInt(candidate.invSerial, -1);
       stored.end();
     }
   }
   Inv_Prop[iKeuze] = candidate;
   // A different model, serial or input selection needs a fresh energy baseline.
   if (previousProperties.invType != Inv_Prop[iKeuze].invType ||
       strcmp(previousProperties.invSerial, Inv_Prop[iKeuze].invSerial) ||
       memcmp(previousProperties.conPanels, Inv_Prop[iKeuze].conPanels,
              sizeof(previousProperties.conPanels))) {
     t_saved[iKeuze] = 0;
     polled[iKeuze] = false;
     Inv_Data[iKeuze].acvL2 = Inv_Data[iKeuze].acvL3 = 0;
   }
   if (iKeuze == inverterCount) {
     energyResetInverterState(iKeuze);
     ++inverterCount;
   }
   request->redirect("/inverter/select?welke=" + String(iKeuze) + "&status=saved");
}

//*******************************************************************************************
//             delete an inverter
// *****************************************************************************************
void handleInverterdel(AsyncWebServerRequest *request)
{
  RosterEdit edit;
  if (!edit.acquired) {
    request->send(409, "text/plain", "ECU busy. Retry the inverter change shortly.");
    return;
  }

  // form action = handleInverterconfig
  // we only collect the data for this specific inverter
  // read the serverargs and copy the values into the variables

   int requestedIndex = -1;
   if (!inverterRequestIndex(request, "inv", false, requestedIndex)) {
     request->send(400, "text/plain", "Missing or invalid inverter index");
     return;
   }
   const int iKeuze = requestedIndex;
   String path = "/Inv_Prop" + String(iKeuze) + ".str";
   const int last = inverterCount - 1;
   const String source = "/Inv_Prop" + String(last) + ".str";
   if (!energyBindHistory() || !detachSlotLimit(iKeuze, Inv_Prop[iKeuze].invSerial) ||
       (last != iKeuze && !detachSlotLimit(last, Inv_Prop[last].invSerial)) ||
       !recoverFile(path) || !(last == iKeuze ? SPIFFS.remove(path) : activateFile(path, source))) {
     request->send(500, "text/plain", "Could not complete inverter deletion.");
     return;
   }
   energyRetireSlot(iKeuze);
   if (last != iKeuze) structCopy(iKeuze, last);
   Inv_Prop[last] = inverters{};
   Inv_Data[last] = inverterdata{};
   t_saved[last] = 0;
   polled[last] = false;
   desiredThrottle[last] = -1;
   inverterLastPollSuccess[last] = 0;
   --inverterCount;

    if (inverterCount > 0) {
      const int nextIndex = min(iKeuze, inverterCount - 1);
      request->redirect("/inverter/select?welke=" + String(nextIndex) + "&status=deleted");
    } else {
      request->redirect("/inverters?status=deleted");
    }
}

bool inverterRequestIndex(AsyncWebServerRequest *request, const char *parameter,
                          bool allowNew, int &result) {
  if (!request || !parameter || !request->hasParam(parameter)) return false;
  const String text = request->getParam(parameter)->value();
  if (text.isEmpty()) return false;
  for (size_t i = 0; i < text.length(); ++i)
    if (!isdigit((unsigned char)text[i])) return false;
  const long parsed = text.toInt();
  const long maximum = allowNew ? inverterCount : inverterCount - 1;
  if (parsed < 0 || parsed > maximum ||
      parsed >= YC600_MAX_NUMBER_OF_INVERTERS) return false;
  result = (int)parsed;
  return true;
}

void printInverters() { 
      if(diagNose == 0 ) return;     
      consoleOut(F(" ****** excisting inverter files ******"));
      for (int x=0; x < inverterCount+1; x++) 
      {
      String bestand = "/Inv_Prop" + String(x) + ".str";
      
      if(SPIFFS.exists(bestand)) 
          {
              consoleOut("filename: " + bestand);
              printStruct(bestand);
          }
         
      }
}

String processor(const String& var)
{
//
  if(var == "LOADBAG") 
  {
    consoleOut(F("found LOADBAG"));
    if(inverterPhysicalPanelCount(iKeuze) == 4)
      {
      return F("showFunction()"); 
      } else {
      return F("hideFunction()");  
      }
  }
  if (var == "INVERTER_NAV") {
    String navigation;
    for (int x = 0; x < inverterCount && x < YC600_MAX_NUMBER_OF_INVERTERS; ++x) {
      navigation += iKeuze == x ? F("<a class=\"button\" aria-current=\"page\" href=\"/inverter/select?welke=")
                               : F("<a class=\"button secondary\" href=\"/inverter/select?welke=");
      navigation += String(x);
      navigation += F("\">");
      const char *name = Inv_Prop[x].invLocation;
      navigation += (name[0] && strcmp(name, "N/A") != 0)
          ? String(name) : "Inverter " + String(x + 1);
      navigation += F("</a>");
    }
    if (inverterCount < YC600_MAX_NUMBER_OF_INVERTERS) {
      navigation += iKeuze == inverterCount
          ? F("<a class=\"button\" aria-current=\"page\" href=\"/inverter/select?welke=99\">Add inverter</a>")
          : F("<a class=\"button secondary\" href=\"/inverter/select?welke=99\">Add inverter</a>");
    }
    return navigation;
  }

  if (var == "INVERTER_INDEX") return String(iKeuze);
  
  if(var == "<FORMPAGE>"){
    consoleOut(F("found FORMPAGE"));
    return(toSend);  
  }

  if(var == "PAIR_ACTION_STYLE") {
    String bestand = "/Inv_Prop" + String(iKeuze) + ".str";
    if(SPIFFS.exists(bestand)) return "flex"; else return "none";
  }

return String(); //return empty when no match
}


// construct the form and write in a file toSend
void inverterForm() {
    if (iKeuze < 0 || iKeuze > inverterCount ||
        iKeuze >= YC600_MAX_NUMBER_OF_INVERTERS) {
      toSend = F("<section class=\"alert\">Invalid inverter selection.</section>");
      return;
    }

    toSend = FPSTR(INVERTER_GENERAL);
    if (iKeuze < inverterCount) {
        // is there a file iKeuze then
        String bestand = "/Inv_Prop" + String(iKeuze) + ".str";
        if(SPIFFS.exists(bestand)) 
       {
        consoleOut("File exists " + bestand);
        //the file exists so we can display the values 
        toSend.replace("{heading}", "INVERTER " + String(iKeuze + 1));
        toSend.replace("000000", String(Inv_Prop[iKeuze].invSerial)); // handled by the script
        toSend.replace("{location}", String(Inv_Prop[iKeuze].invLocation));
        toSend.replace("{idx}", String(Inv_Prop[iKeuze].invIdx));
        toSend.replace("{cal}", String(Inv_Prop[iKeuze].calib));
        
        // the selectboxes
        if (Inv_Prop[iKeuze].conPanels[0]) { toSend.replace("#1check", "checked");}
        if (Inv_Prop[iKeuze].conPanels[1]) { toSend.replace("#2check", "checked");}
                
        toSend.replace("invtype_" + String(Inv_Prop[iKeuze].invType), "selected");
        if (inverterPhysicalPanelCount(iKeuze) == 4) {
          if (Inv_Prop[iKeuze].conPanels[2]) toSend.replace("#3check", "checked");
          if (Inv_Prop[iKeuze].conPanels[3]) toSend.replace("#4check", "checked");
        }

        if(String(Inv_Prop[iKeuze].invID) != "0000") 
        {
           toSend.replace("unpaired", String(Inv_Prop[iKeuze].invID) );
        }

        } else {
          toSend = F("<section class=\"alert\">The selected inverter configuration is missing.</section>");
        }
    } else {
      // The slot is not persistent until Save is pressed. Reset it so an
      // abandoned or previously deleted entry cannot leak into a new form.
      Inv_Prop[iKeuze] = inverters{};
      Inv_Data[iKeuze] = inverterdata{};
      Inv_Prop[iKeuze].invType = 2;
      Inv_Prop[iKeuze].conPanels[2] = false;
      Inv_Prop[iKeuze].conPanels[3] = false;
      toSend.replace("invtype_2", "selected");
      toSend.replace("000000", "");
      toSend.replace("{location}", "");
      toSend.replace("{idx}", "0");
      toSend.replace("{cal}", "0");
      toSend.replace("{heading}", "NEW INVERTER");
    }
// now we have toSend ready to include in the inverterpage
}

void structCopy(int a, int b) {

//  char invLocation[13] = "N/A";
//  char invSerial[13]   = "000000000000";
//  char invID[5]        = "0000";
//  int  invType         = 0;
//  int  invIdx          = 0;
//  bool conPanels[4]    = {true,true,true,true}; 

   // Keep persistent settings and the live snapshot aligned when the final
   // inverter is moved into a deleted index.
   Inv_Prop[a] = Inv_Prop[b];
   Inv_Data[a] = Inv_Data[b];
   polled[a] = polled[b];
   t_saved[a] = t_saved[b];
   memcpy(en_saved[a], en_saved[b], sizeof(en_saved[a]));
   desiredThrottle[a] = desiredThrottle[b];
   inverterLastPollSuccess[a] = inverterLastPollSuccess[b];
   energyMoveInverterState(a, b);
   // now write file a and remove file b
}
