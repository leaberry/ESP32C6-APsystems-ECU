// Formats 1 through 5 are existing wire contracts. A trailing slash in
// the configured topic selects a separate topic for each Domoticz index.
void mqttPoll(int which) {

if(Mqtt_Format == 0) return;

  char Mqtt_send[40]={0};
  strlcpy(Mqtt_send, Mqtt_outTopic, sizeof(Mqtt_send));
  size_t mqttTopicLength = strlen(Mqtt_send);
  if(mqttTopicLength && Mqtt_send[mqttTopicLength-1] == '/' ) {
    strlcat(Mqtt_send, String(Inv_Prop[which].invIdx).c_str(), sizeof(Mqtt_send));
  }
  bool reTain = false;
  char pan[96]={0};
  char tail[64]={0};
  char toMQTT[512]={0};

   switch( Mqtt_Format)  {
    case 1:
       snprintf(toMQTT, sizeof(toMQTT), "{\"idx\":%d,\"nvalue\":0,\"svalue\":\"%.1f;%.2f\"}" , Inv_Prop[which].invIdx , Inv_Data[which].pw_total, Inv_Data[which].en_total);
       break;

     case 2:
       snprintf(toMQTT, sizeof(toMQTT), "{\"inv\":\"%d\",\"temp\":\"%.1f\",\"p0\":\"%.1f\",\"p1\":\"%.1f\",\"p2\":\"%.1f\",\"p3\":\"%.1f\",\"energy\":\"%.2f\"}" ,which, Inv_Data[which].heath, Inv_Data[which].power[0],Inv_Data[which].power[1], Inv_Data[which].power[2], Inv_Data[which].power[3], Inv_Data[which].en_total);
       break;

   case 3:
       snprintf(toMQTT, sizeof(toMQTT), "{\"inv_serial\":\"%s\",\"freq\":%.1f,\"temp\":%.1f,\"acv\":%.1f,\"signal\":%.1f,\"polled\":%d" , Inv_Prop[which].invSerial, Inv_Data[which].freq, Inv_Data[which].heath, Inv_Data[which].acv, Inv_Data[which].sigQ, polled[which]);
       if (Inv_Prop[which].invType == 3) {
         snprintf(pan, sizeof(pan), ",\"acv0\":%.1f,\"acv1\":%.1f,\"acv2\":%.1f",
                  Inv_Data[which].acv, Inv_Data[which].acvL2, Inv_Data[which].acvL3);
         strlcat(toMQTT, pan, sizeof(toMQTT));
       }
       if( inverterPhysicalPanelCount(which) == 4 ) { // qs1
           snprintf(pan, sizeof(pan), ",\"dcv\":[%.1f,%.1f,%.1f,%.1f]", Inv_Data[which].dcv[0], Inv_Data[which].dcv[1],Inv_Data[which].dcv[2],Inv_Data[which].dcv[3]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"dcc\":[%.1f,%.1f,%.1f,%.1f]", Inv_Data[which].dcc[0], Inv_Data[which].dcc[1],Inv_Data[which].dcc[2],Inv_Data[which].dcc[3]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"pwr\":[%.1f,%.1f,%.1f,%.1f]", Inv_Data[which].power[0], Inv_Data[which].power[1],Inv_Data[which].power[2],Inv_Data[which].power[3]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"pwr_total\":%.2f", Inv_Data[which].pw_total);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"en\":[%.2f,%.2f,%.2f,%.2f]", en_saved[which][0], en_saved[which][1], en_saved[which][2], en_saved[which][3]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"energy_total\":%.2f}", Inv_Data[which].en_total);
           strlcat(toMQTT, pan, sizeof(toMQTT));
       } else {
           snprintf(pan, sizeof(pan), ",\"dcv\":[%.1f,%.1f]", Inv_Data[which].dcv[0], Inv_Data[which].dcv[1]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"dcc\":[%.1f,%.1f]", Inv_Data[which].dcc[0], Inv_Data[which].dcc[1]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"pwr\":[%.1f,%.1f]", Inv_Data[which].power[0], Inv_Data[which].power[1]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"pwr_total\":%.2f", Inv_Data[which].pw_total);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"en\":[%.2f,%.2f]", en_saved[which][0], en_saved[which][1]);
           strlcat(toMQTT, pan, sizeof(toMQTT));
           snprintf(pan, sizeof(pan), ",\"energy_total\":%.2f}", Inv_Data[which].en_total);
           strlcat(toMQTT, pan, sizeof(toMQTT));
       }
       reTain=true;
       break;
    case 4:
        snprintf(toMQTT, sizeof(toMQTT), "{\"inv_serial\":\"%s\",\"freq\":%.1f,\"temp\":%.1f,\"acv\":%.1f" , Inv_Prop[which].invSerial, Inv_Data[which].freq, Inv_Data[which].heath, Inv_Data[which].acv);
        if (Inv_Prop[which].invType == 3) {
          snprintf(pan, sizeof(pan), ",\"acv0\":%.1f,\"acv1\":%.1f,\"acv2\":%.1f",
                   Inv_Data[which].acv, Inv_Data[which].acvL2, Inv_Data[which].acvL3);
          strlcat(toMQTT, pan, sizeof(toMQTT));
        }
        snprintf(pan, sizeof(pan), ",\"ch0\":[%.1f,%.1f,%.1f,%.2f]", Inv_Data[which].dcv[0], Inv_Data[which].dcc[0], Inv_Data[which].power[0], en_saved[which][0]);
        strlcat(toMQTT, pan, sizeof(toMQTT));
        snprintf(pan, sizeof(pan), ",\"ch1\":[%.1f,%.1f,%.1f,%.2f]", Inv_Data[which].dcv[1], Inv_Data[which].dcc[1], Inv_Data[which].power[1], en_saved[which][1]);
        strlcat(toMQTT, pan, sizeof(toMQTT));

        if( inverterPhysicalPanelCount(which) == 4 ) { // add ch2 and ch3
            snprintf(pan, sizeof(pan), ",\"ch2\":[%.1f,%.1f,%.1f,%.2f]", Inv_Data[which].dcv[2], Inv_Data[which].dcc[2], Inv_Data[which].power[2], en_saved[which][2]);
            strlcat(toMQTT, pan, sizeof(toMQTT));
            snprintf(pan, sizeof(pan), ",\"ch3\":[%.1f,%.1f,%.1f,%.2f]", Inv_Data[which].dcv[3], Inv_Data[which].dcc[3], Inv_Data[which].power[3], en_saved[which][3]);
            strlcat(toMQTT, pan, sizeof(toMQTT));
        }
        snprintf(tail, sizeof(tail), ",\"totals\":[%.1f,%.2f]}", Inv_Data[which].pw_total, Inv_Data[which].en_total);
        strlcat(toMQTT, tail, sizeof(toMQTT));
        reTain=true;
        break;

     case 5: // for thingspeak we have a different format
       snprintf(toMQTT, sizeof(toMQTT), "field1=%d&field2=%.1f&field3=%.1f&field4=%.1f&field5=%.1f&field6=%.1f&field7=%.2f&status=MQTTPUBLISH" ,which, Inv_Data[which].heath, Inv_Data[which].power[0],Inv_Data[which].power[1], Inv_Data[which].power[2], Inv_Data[which].power[3], Inv_Data[which].en_total);
       reTain=false;
       break;
    }

   legacyOutbox.put(which, Mqtt_send, toMQTT, reTain);
}
