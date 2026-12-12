void handle_Serial () {
      size_t used = 0;
      bool truncated = false;
      InputBuffer_Serial[0] = '\0'; // make it like empty
      byte SerialInByte;  
      delay(200); // wait untill maybe more data available
      Serial.println("serial data available: " + String(Serial.available()) );
  
      while(Serial.available()) {
             SerialInByte=Serial.read(); 
            
            if(isprint(SerialInByte)) {
              if (used + 1 < sizeof(InputBuffer_Serial)) InputBuffer_Serial[used++] = SerialInByte;
              else truncated = true;
            }    
            if(SerialInByte=='\n') {                                              // new line character
              break;
            }
       }  
     InputBuffer_Serial[used] = 0;
     if (truncated) { Serial.println("Command too long"); return; }
     Serial.println("InputBuffer_Serial = " + String(InputBuffer_Serial) );
     diagNose = 2; // direct the output to serial
     Serial.println("\nType 10;HELP to list available commands");
     if (strlen(InputBuffer_Serial) > 6) {
       if (strncmp (InputBuffer_Serial,"10;",3) == 0) {
  
          if (strncasecmp(InputBuffer_Serial+3,"HELP",4) == 0) {
              scroll(4);
              Serial.println(F("*** AVAILABLE COMMANDS ***"));
              Serial.println(F("10;POLL=x; (poll inverter nr x (9=all))")); 
              Serial.println(F("10;QUERY=x; (read the limit on YC600, QS1 or DS3)"));
              Serial.println(F("10;ZBT=; (send zigbee message, e.g. 10;zbt=2101 (ping))"));
              Serial.println(F("10;SENDRAW=; (send raw zbmessage, no FE checksum etc)"));
              Serial.println(F("10;DUMPLOG; (print the in-memory diagnostic trace)"));
              Serial.println(F("10;HEALTH; (perform healthcheck zigbee)"));
              Serial.println(F("10;REBOOT_INVERTER=x; (reboot an unresponsive inverter)"));
              Serial.println(F("10;EDIT=x-AABB; (edit the id of an inverter)"));
              Serial.println(F("10;THROTTLE=x-300; (throttle inv x 300)"));
              #ifdef TEST
              Serial.println(F("10;TESTINV; (decode a testanswer for inv 0)"));
              #endif
              return;
          } else 

          if (!strncasecmp(InputBuffer_Serial+3, "REBOOT_INVERTER=",16)) {
            if (!operations.submit(Job::RebootInverter,consoleSlot(InputBuffer_Serial+19)))
              Serial.println("ECU busy or invalid inverter");
            return;
          } else if (strncasecmp(InputBuffer_Serial+3,"INV_REBOOT",10) == 0) {
            scroll(2);
              scroll(4);
              Serial.println(F("\nYou can reboot an inverter when it stopped working."));
              Serial.println(F("Characteristics: not responsive, (slow blinking red led)."));
              Serial.println(F("\ntype REBOOT_INVERTER=x (x=inverternumber 0, 1 etc.)"));
              Serial.println(F("\nDISCLAIMER: THIS HAS NOT BEEN TESTED, USE AT YOUR OWN RISK!"));
              return;
          } else
              
// // ********************** zigbee test new*****************************          
        if (strncasecmp(InputBuffer_Serial+3,"ZBT=",4) == 0) { 
            testMessage(false);
            return;             
        } else 
          // // ********************** zigbee raw *****************************          
        if (strncasecmp(InputBuffer_Serial+3,"SENDRAW=",8) == 0) { 
            rawMessage(false);
            return; 
        } else 
          
           if (strncasecmp(InputBuffer_Serial+3,"EDIT=",5) == 0) {
             RosterEdit edit;
             if (!edit.acquired) { Serial.println("ECU busy"); return; }
             int kz = String(InputBuffer_Serial[8]).toInt();
            Serial.print(F("received EDIT=")); Serial.println(String(kz) ); 
              if ( kz > inverterCount-1 ) {
              Serial.println(F("\n\nerror, no such inverter"));
              return;  
              }
              char invid[5] = {};
              for(int i=10;  i<14; i++) { invid[i-10] = InputBuffer_Serial[i]; }
              Serial.print(F("\n\nedit inverter ")); Serial.println(String(kz));
              Serial.print(F("id = ")); Serial.println(String(invid));
              strncpy(Inv_Prop[kz].invID, invid, 4);
              String bestand = "/Inv_Prop" + String(kz) + ".str"; // /Inv_Prop0.str
              if (!writeStruct(bestand, kz)) {
                leesStruct(bestand);
                Serial.println("Inverter save failed");
              }
              return;
          } else          
          
          if (!strncasecmp(InputBuffer_Serial+3,"POLL=",5)) {
            int slot = consoleSlot(InputBuffer_Serial+8);
            if (!(slot == 9 ? operations.submit(Job::PollAll) : operations.submit(Job::Poll,slot)))
              Serial.println("ECU busy or invalid inverter");
            return;
          } else
            if (strncasecmp(InputBuffer_Serial+3,"THROTTLE=",9) == 0) {
            //input can be 10;EDIT=0-AABB; 
            char *first = InputBuffer_Serial + 12;
            char *second = strchr(first, '-');
            if (!second) return;
            *second = '\0';
            int kz = atoi(first);
            int watt = atoi(second + 1);
            if (!inverterSupportsThrottle(kz) || watt < 20 || watt > 500) {
              Serial.println("invalid or unsupported throttle request");
              return;
            }
            if (!operations.submit(Job::Limit, kz, watt)) Serial.println("ECU busy");
            return;
          } else 
          if (!strncasecmp(InputBuffer_Serial+3, "QUERY=", 6)) {
            int slot = consoleSlot(InputBuffer_Serial+9);
            if (!inverterSupportsThrottle(slot)) Serial.println("Unsupported inverter");
            else if (!operations.submit(Job::Query,slot)) Serial.println("ECU busy");
            return;
          } else
           if (strncasecmp(InputBuffer_Serial+3,"DUMPLOG",7) == 0) {
              diagnosticsDumpToSerial();
              return;
          } else

           if (strncasecmp(InputBuffer_Serial+3,"FILES",5) == 0) {
              showDir();
              return;  
          } else

           if (strncasecmp(InputBuffer_Serial+3,"INIT_N",6) == 0) {  
              Serial.println(F("\n\ninit the zb system for normal operation"));
              coordinator(true); // start coordinator for normal ops
              return;             
          } else
           
           if (strncasecmp(InputBuffer_Serial+3,"HEALTH",6) == 0) {  
              Serial.println(F("\n\nchecking the ZB system"));
              healthCheck();
              return;             
          } else
  
            if (strncasecmp(InputBuffer_Serial+3,"TESTMQTT",8) == 0) {  
              ws.textAll("test mosquitto");
              if (!operations.submit(Job::TestBroker)) Serial.println("ECU busy");
              diagNose=true;
              return;             

          } else 

#ifdef TEST
      if (strncasecmp(InputBuffer_Serial+3, "TESTINV",7) == 0)  
      {
        Serial.println("command = " + String(InputBuffer_Serial) );  
      if(testCounter > 1) { 
        testCounter=0; // reset testcounter
        // make all values null
        resetValues(true, false);
      }
      testDecode(); // test a fake polling answer for the invType
    //}
      return;
      } else
#endif    
          {
          // if we are here no command was reconnized
          Serial.print( String(InputBuffer_Serial)); Serial.println(F(" INVALID COMMAND" ));     
          }
       } // end if if (strncmp (InputBuffer_Serial,"10;",3) == 0)
    
    } //  end if strlen(InputBuffer_Serial) > 6
    Serial.print(String(InputBuffer_Serial)); Serial.println(F(" UNKNOWN COMMAND"));
  // the buffercontent is not making sense so we empty the buffer
  empty_serial();
} // 

  void scroll(int aantal) {
    for (int x=0;x<aantal; x++) { Serial.println(F("\n")); }
  }
