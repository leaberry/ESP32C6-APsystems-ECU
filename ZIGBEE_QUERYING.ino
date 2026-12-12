void querying(int which) {
    if (!inverterSupportsThrottle(which)) return;

    consoleOut("query inverter " + String(which));
    char queryCommand[65] = {0};
    char ecu_id_reverse[13];
    ECU_REVERSE().toCharArray(ecu_id_reverse, 13);    
    snprintf(queryCommand, sizeof(queryCommand), "2401%s1414060001000F13%sFBFB06DE000000000000E4FEFE", Inv_Prop[which].invID, ecu_id_reverse);
    consoleOut("raw queryCommand :" + String(queryCommand));
    
    if(zigbeeUp != 1) 
    {
      consoleOut(F("skipping query, coordinator down!")); //
      return;
    }
    
    empty_serial2();
    if (!sendZB(queryCommand)) return;
    errorCode = decodeQueryAnswer(which);     
    switch( errorCode )
    {
        case 0:
                 yield();
                 break;
        default:
              consoleOut("query failed with errorcode " + String(errorCode)); 
    }
}


// ******************************************************************
//                    decode query zigbee answer
// ******************************************************************
int decodeQueryAnswer(int slot)
{
    if (!inverterSupportsThrottle(slot)) return 15;
    char messageToDecode[CC2530_MAX_SERIAL_BUFFER_SIZE] = {0};
      char s_d[CC2530_MAX_SERIAL_BUFFER_SIZE] = {0};
    char *payload;
    consoleOut("decoding inverter " + String(slot));
    // Control acknowledgments may arrive before the fragmented limit readback.
    // Bound both time and frame count, and never interpret an ACK as a limit.
    const uint32_t started = millis();
    for (unsigned attempt = 0; attempt < 8 && millis() - started < 4000; ++attempt) {
      strcpy(messageToDecode, readZB(s_d));
      if (readCounter == 0) return 50;
      if (!strstr(messageToDecode, "4481")) continue;
      payload = split(messageToDecode, "FBFB");
      if (!payload) continue;
      const bool ds3 = Inv_Prop[slot].invType == 2;
      const size_t payloadChars = strlen(payload);
      // DS3 page-B replies use command DD / page DE. The following metadata
      // varies (captured 01 00 and 01 04); it is not a reply signature.
      if (ds3 ? (payloadChars < 6 || strncmp(payload + 2, "DDDE", 4))
              : strncmp(payload, "4DDE", 4)) {
        consoleOut("ignoring non-readback power-control response");
        continue;
      }
      if (ds3) {
        // payload excludes FBFB: len | cmd/body | sum16 | FEFE.
        // Require the complete power field and the declared frame boundary,
        // including a valid checksum, before trusting its fixed field offset.
        if (payloadChars < 22 || (payloadChars & 1)) return 15;
        for (size_t i = 0; i < payloadChars - 4; ++i)
          if (!isxdigit((unsigned char)payload[i])) return 15;
        char lengthHex[3] = {payload[0], payload[1], '\0'};
        const size_t bodyLength = strtoul(lengthHex, nullptr, 16);
        if (bodyLength < 6 || payloadChars != (bodyLength + 5) * 2 ||
            strcmp(payload + payloadChars - 4, "FEFE")) {
          consoleOut("invalid DS3 power-limit readback length or trailer");
          return 15;
        }
        uint16_t sum = 0;
        for (size_t i = 0; i <= bodyLength; ++i) {
          char byteHex[3] = {payload[i * 2], payload[i * 2 + 1], '\0'};
          sum += strtoul(byteHex, nullptr, 16);
        }
        char checksumHex[5] = {0};
        memcpy(checksumHex, payload + (bodyLength + 1) * 2, 4);
        if (sum != strtoul(checksumHex, nullptr, 16)) {
          consoleOut("invalid DS3 power-limit readback checksum");
          return 15;
        }
      } else if (payloadChars < 14 || !strstr(payload, "FEFE")) return 15;
      consoleOut("payload " + String(payload));

    if (!ds3) {
    // YC600 and QS1 encode the limit in the two bytes before 3B66.
    const char *target = "3B66";
    char *ptr = strstr(payload, target); // find "3B66"
    if (ptr != NULL && ptr - payload >= 4) {
        char before[5];
        strncpy(before, ptr - 4, 4);
        before[4] = '\0';
        for (int i = 0; i < 4; ++i) if (!isxdigit((unsigned char)before[i])) return 15;
        int decimalValue = (int)strtol(before, NULL, 16) / 28.89; // convert from hex string to int
        int programmedVal = decimalValue - Inv_Prop[slot].calib;
        consoleOut("power value YC600 = " + String(decimalValue));
        consoleOut("desiredThrottle[slot] = " + String(desiredThrottle[slot]));
        
        if(abs(desiredThrottle[slot] - programmedVal) > 2) return 16;
        } else {
        consoleOut("0x3B66 not found or not enough characters before it.");
        return 15;
       }
    } else {
     // DS3 uses a fixed field at byte five of the validated payload.
     char powval[5] = {0}; // 4 chars + null terminator
     for (int i = 10; i < 14; ++i) if (!isxdigit((unsigned char)payload[i])) return 15;
     memcpy(powval, payload + 10, 4);
     int decimalValue = (int)strtol(powval, NULL, 16) / 16.59;
     String term="power value DS3 = " + String(powval) + " this is dec. " + String(decimalValue);
     int programmedVal = decimalValue - Inv_Prop[slot].calib;

     consoleOut(term);
     consoleOut("desiredThrottle[slot] = " + String(desiredThrottle[slot]));
     if(abs(desiredThrottle[slot] - programmedVal) > 2) return 15;
    }
    
    return 0;
    }
    return 50; // No matching readback before the bounded receive window ended.
} 