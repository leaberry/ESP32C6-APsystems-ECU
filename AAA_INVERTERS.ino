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

   int requestedIndex = -1;
   if (!inverterRequestIndex(request, "inv", true, requestedIndex)) {
     request->send(400, "text/plain", "Missing or invalid inverter index");
     return;
   }
   const int selectedSlot = requestedIndex;
   if (selectedSlot < 0 || selectedSlot >= YC600_MAX_NUMBER_OF_INVERTERS ||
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
   const inverters previousProperties = Inv_Prop[selectedSlot];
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
   bool newOwner = selectedSlot == inverterCount || strcmp(candidate.invSerial, previousProperties.invSerial);
   if (newOwner && (!energyBindHistory() ||
       !detachSlotLimit(selectedSlot, selectedSlot == inverterCount ? nullptr : previousProperties.invSerial))) {
     request->send(500, "text/plain", "Cannot preserve history or saved limits. Check storage.");
     return;
   }
   const String path = "/Inv_Prop" + String(selectedSlot) + ".str";
   if (!replaceBytes(path, (const uint8_t *)&candidate, sizeof(candidate))) {
     request->send(500, "text/plain", "Could not save inverter settings.");
     return;
   }
   if (newOwner) {
     if (selectedSlot < inverterCount) energyRetireSlot(selectedSlot);
     Inv_Data[selectedSlot] = inverterdata{};
     inverterLastPollSuccess[selectedSlot] = 0;
     t_saved[selectedSlot] = 0;
     polled[selectedSlot] = false;
     desiredThrottle[selectedSlot] = -1;
     Preferences stored;
     if (stored.begin(POWER_LIMIT_NAMESPACE, true)) {
       desiredThrottle[selectedSlot] = stored.getInt(candidate.invSerial, -1);
       stored.end();
     }
   }
   Inv_Prop[selectedSlot] = candidate;
   // A different model, serial or input selection needs a fresh energy baseline.
   if (previousProperties.invType != Inv_Prop[selectedSlot].invType ||
       strcmp(previousProperties.invSerial, Inv_Prop[selectedSlot].invSerial) ||
       memcmp(previousProperties.conPanels, Inv_Prop[selectedSlot].conPanels,
              sizeof(previousProperties.conPanels))) {
     t_saved[selectedSlot] = 0;
     polled[selectedSlot] = false;
     Inv_Data[selectedSlot].acvL2 = Inv_Data[selectedSlot].acvL3 = 0;
   }
   if (selectedSlot == inverterCount) {
     energyResetInverterState(selectedSlot);
     ++inverterCount;
   }
   request->redirect("/inverter/select?welke=" + String(selectedSlot) + "&status=saved");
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
   const int selectedSlot = requestedIndex;
   String path = "/Inv_Prop" + String(selectedSlot) + ".str";
   const int last = inverterCount - 1;
   const String source = "/Inv_Prop" + String(last) + ".str";
   if (!energyBindHistory() || !detachSlotLimit(selectedSlot, Inv_Prop[selectedSlot].invSerial) ||
       (last != selectedSlot && !detachSlotLimit(last, Inv_Prop[last].invSerial)) ||
       !recoverFile(path) || !(last == selectedSlot ? SPIFFS.remove(path) : activateFile(path, source))) {
     request->send(500, "text/plain", "Could not complete inverter deletion.");
     return;
   }
   energyRetireSlot(selectedSlot);
   if (last != selectedSlot) moveLiveInverter(selectedSlot, last);
   Inv_Prop[last] = inverters{};
   Inv_Data[last] = inverterdata{};
   t_saved[last] = 0;
   polled[last] = false;
   desiredThrottle[last] = -1;
   inverterLastPollSuccess[last] = 0;
   --inverterCount;

    if (inverterCount > 0) {
      const int nextIndex = min(selectedSlot, inverterCount - 1);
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
      consoleOut(F(" ****** existing inverter files ******"));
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

String inverterNavigation(int selectedSlot) {
    String navigation;
    for (int x = 0; x < inverterCount && x < YC600_MAX_NUMBER_OF_INVERTERS; ++x) {
      navigation += selectedSlot == x ? F("<a class=\"button\" aria-current=\"page\" href=\"/inverter/select?welke=")
                               : F("<a class=\"button secondary\" href=\"/inverter/select?welke=");
      navigation += String(x);
      navigation += F("\">");
      const char *name = Inv_Prop[x].invLocation;
      navigation += (name[0] && strcmp(name, "N/A") != 0)
          ? webEscape(name) : "Inverter " + String(x + 1);
      navigation += F("</a>");
    }
    if (inverterCount < YC600_MAX_NUMBER_OF_INVERTERS) {
      navigation += selectedSlot == inverterCount
          ? F("<a class=\"button\" aria-current=\"page\" href=\"/inverter/select?welke=99\">Add inverter</a>")
          : F("<a class=\"button secondary\" href=\"/inverter/select?welke=99\">Add inverter</a>");
    }
    return navigation;
}

void sendInverterForm(AsyncWebServerRequest *request, int selectedSlot) {
    // Render before handing the response to AsyncTCP. A second tab can
    // select another slot while the first response is still being sent.
    String form = FPSTR(INVERTER_GENERAL);
    if (selectedSlot < inverterCount) {
        form.replace("{heading}", "INVERTER " + String(selectedSlot + 1));
        form.replace("000000", String(Inv_Prop[selectedSlot].invSerial)); // handled by the script
        form.replace("{location}", webEscape(Inv_Prop[selectedSlot].invLocation));
        form.replace("{idx}", String(Inv_Prop[selectedSlot].invIdx));
        form.replace("{cal}", String(Inv_Prop[selectedSlot].calib));
        
        // the selectboxes
        if (Inv_Prop[selectedSlot].conPanels[0]) { form.replace("#1check", "checked");}
        if (Inv_Prop[selectedSlot].conPanels[1]) { form.replace("#2check", "checked");}
                
        form.replace("invtype_" + String(Inv_Prop[selectedSlot].invType), "selected");
        if (inverterPhysicalPanelCount(selectedSlot) == 4) {
          if (Inv_Prop[selectedSlot].conPanels[2]) form.replace("#3check", "checked");
          if (Inv_Prop[selectedSlot].conPanels[3]) form.replace("#4check", "checked");
        }

        if(String(Inv_Prop[selectedSlot].invID) != "0000")
        {
           form.replace("unpaired", String(Inv_Prop[selectedSlot].invID) );
        }

    } else {
      form.replace("invtype_2", "selected");
      form.replace("000000", "");
      form.replace("{location}", "");
      form.replace("{idx}", "0");
      form.replace("{cal}", "0");
      form.replace("{heading}", "NEW INVERTER");
    }
    String page = FPSTR(INVCONFIG_START);
    page.replace("%LOADBAG%", selectedSlot < inverterCount && inverterPhysicalPanelCount(selectedSlot) == 4
                                 ? "showFunction()" : "hideFunction()");
    page.replace("%PAIR_ACTION_STYLE%", selectedSlot < inverterCount ? "flex" : "none");
    page.replace("%INVERTER_INDEX%", String(selectedSlot));
    page.replace("%INVERTER_NAV%", inverterNavigation(selectedSlot));
    page.replace("%<FORMPAGE>%", form);
    request->send(200, "text/html", page);
}

void moveLiveInverter(int a, int b) {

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
}
