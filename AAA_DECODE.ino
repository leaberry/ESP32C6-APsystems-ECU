#include "QT2_PROTOCOL.h"

int decodePollAnswer(int which) {
    char message[CC2530_MAX_SERIAL_BUFFER_SIZE] = {};
    readZB(message);
    if (readCounter == 0) return 50;
    return decodePollMessage(which, message);
}

int decodePollMessage(int which, const char *message)
{
    if (which < 0 || which >= inverterCount) return 15;
    Qt2Telemetry qt2 = {};
    const bool qt2WasOnGrid = Inv_Data[which].freq > 0;
    char messageToDecode[CC2530_MAX_SERIAL_BUFFER_SIZE] = {0};
  
    char s_d[CC2530_MAX_SERIAL_BUFFER_SIZE] = {0};
   
    float en_old[4] = {0}; // energy old
    int t_extr  = 0;
    int ts = 0;
    bool establishBaseline = false;
    float total_pwr = 0;
  
    snprintf(messageToDecode, sizeof(messageToDecode), "%s", message);

    consoleOut("decodePollAnswer inverter " + String(which) );
 
    char *tail;
    int fault=0;               //FE0164010064  FE034480001400D3

    if(strstr(messageToDecode,  "FE01640100") == NULL) // answer to AF_DATA_REQUEST 00=success
    {
     consoleOut( "AF_DATA_REQUEST failed" );
     fault = 10;    
    } else
    if (strstr(messageToDecode, "FE03448000") == NULL) //  AF_DATA_CONFIRM the 00 byte = success
    {
      consoleOut("no AF_DATA_CONFIRM");
      fault = 11;
    } else
    if (strstr(messageToDecode, "FE0345C4") == NULL) //  ZDO_SRC_RTG_IND
    {
      consoleOut("no route receipt");
    } else 
    if (strstr(messageToDecode, "4481") == NULL)
    {
      consoleOut("no  AF_INCOMING_MSG");
      fault=13;
    }
    if(fault > 9 ) {
       memset(&messageToDecode, 0, sizeof(messageToDecode)); //zero out 
       delayMicroseconds(250); 
      return fault;
    }
   
    if (strlen(messageToDecode) < 223) // this message is not long enough to be valid inverter data
    {
       consoleOut("ignoring, received " + String(messageToDecode) );
       return 15;
    }    
        
    tail = strstr(messageToDecode, "44810000");
    if (!tail) return 15;
    tail += 8;
    if (strlen(tail) < 30) return 15;
    if (Inv_Prop[which].invType == 3) {
      // Validate the stripped ASDU, not the length of its transport wrapper.
      const int hi = qt2Nibble(tail[28]), lo = qt2Nibble(tail[29]);
      if (hi < 0 || lo < 0 || ((hi << 4) | lo) != 105 ||
          !decodeQt2(tail + 30, strlen(tail + 30), Inv_Prop[which].invSerial, qt2)) {
        consoleOut("invalid QT2 telemetry frame");
        return 15;
      }
    }
    // The transport wrapper reports link quality on a 0..255 scale.
    Inv_Data[which].sigQ = (extractValue(14, 2, 1, 0, tail) * 100 / 255 );
    consoleOut( "extracted sigQ = " + String(Inv_Data[which].sigQ) );
    // Offsets below count hex characters from the application payload.
    snprintf(s_d, sizeof(s_d), "%s", tail + 30);

      if( Inv_Prop[which].invType == 2 ) 
      {
        consoleOut( "decoding a DS3 inverter");
        Inv_Data[which].acv = extractValue(68, 4, 1, 0, s_d) / 3.8 ;
        consoleOut( "extracted ACV = " + String(Inv_Data[which].acv) );
        
        Inv_Data[which].freq = extractValue(72, 4, 1, 0, s_d)/100;
        consoleOut( "extracted FREQ = " + String(Inv_Data[which].freq) );
        
        Inv_Data[which].heath = extractValue(96, 4, 1, 0, s_d)*0.0198 - 23.84;
        consoleOut( "extracted HEATH = " + String(Inv_Data[which].heath) );
        
         Inv_Data[which].dcv[0] = extractValue( 52, 4, 1, 0, s_d ) * (float)1 / (float)48;
         Inv_Data[which].dcv[1] = extractValue( 56, 4, 1, 0, s_d ) * (float)1 / (float)48;
         Inv_Data[which].dcc[0] =  extractValue(60, 4, 1, 0, s_d ) * 0.0125;
         Inv_Data[which].dcc[1] =  extractValue(64, 4, 1, 0, s_d ) * 0.0125;
      } else if (Inv_Prop[which].invType == 3) {
        Inv_Data[which].acv = qt2.acv[0];
        Inv_Data[which].acvL2 = qt2.acv[1];
        Inv_Data[which].acvL3 = qt2.acv[2];
        Inv_Data[which].freq = qt2.frequency;
        Inv_Data[which].heath = qt2.temperature;
        for (int panel = 0; panel < 4; ++panel) {
          Inv_Data[which].dcv[panel] = qt2.dcv[panel];
          Inv_Data[which].dcc[panel] = qt2.dcc[panel];
        }
      } else {
         
        Inv_Data[which].acv = extractValue(56, 4, 1, 0, s_d) * ((float)1 / (float)1.3277) / 4 ;
        
        Inv_Data[which].freq = 50000000 / extractValue(24, 6, 1, 0, s_d) ;
         
        Inv_Data[which].heath = extractValue(20, 4, 0.2752F, -258.7F, s_d);

         Inv_Data[which].dcv[1] = (extractValue( 48, 2, (float)16, 0, s_d ) + extractValue(46, 1, 1, 0, s_d)) * (float)82.5 / (float)4096;

         Inv_Data[which].dcv[0] = (extractValue( 54, 2, (float)16, 0, s_d ) + extractValue(52, 1, 1, 0, s_d)) * (float)82.5 / (float)4096;

         Inv_Data[which].dcc[1] = (extractValue(47, 1, (float)256, 0, s_d) + extractValue(44, 2, 1, 0, s_d)) * (float)27.5 / (float)4096; //[A]

         Inv_Data[which].dcc[0] = (extractValue(53, 1, (float)256, 0, s_d) + extractValue(50, 2, 1, 0, s_d)) * (float)27.5 / (float)4096; 

        if(Inv_Prop[which].invType == 1) //SQ1 inverter
        {
          Inv_Data[which].dcv[2] = (extractValue( 42, 2, (float)16, 0, s_d ) + extractValue(40, 1, 1, 0, s_d)) * (float)82.5 / (float)4096;
          Inv_Data[which].dcv[3] =  ( extractValue( 36, 2, (float)16, 0, s_d ) + extractValue(34, 1, 1, 0, s_d) ) * (float)82.5 / (float)4096;         // ***************************  current  *****************************************
          Inv_Data[which].dcc[2] = ( extractValue( 41, 1, (float)256, 0, s_d ) + extractValue(38, 2, 1, 0, s_d) ) * (float)27.5 / (float)4096; 
           Inv_Data[which].dcc[3] = ( extractValue( 35, 1, (float)256, 0, s_d ) + extractValue(32, 2, 1, 0, s_d)) * (float)27.5 / (float)4096;
        }  
      }      
            yield();

    // Average power in watts is the panel's Wh increment divided by
    // elapsed inverter time in hours. Receive time can include retries.
    switch (Inv_Prop[which].invType) {
      case 3:
         t_extr = qt2.timestamp;
         break;
      case 0: // yc600
         t_extr = extractValue(34, 4, 1, 0, s_d); // dataframe timestamp
         break;
      case 1: // qs1
         t_extr = extractValue(60, 4, 1, 0, s_d); // dataframe timestamp
         break;
       case 2: //ds3 offset 38
         t_extr = (int)extractValue(76, 4, 1, 0, s_d); // dataframe timestamp ds3
         break;
    }
    
    // A fresh ECU has no matching energy baseline even though the inverter's
    // uptime and energy counters are already non-zero. Treating those totals as
    // one new interval produced a false power spike and double-counted energy
    // after every ECU reboot. A backwards/non-advancing inverter clock also
    // requires a fresh baseline.
    establishBaseline = t_saved[which] == 0 || t_extr <= t_saved[which];
    // QT2 counters creep in both mains-off captures. Do not credit that as AC
    // energy, or carry an interval across grid loss/recovery into production.
    if (Inv_Prop[which].invType == 3 && (!qt2WasOnGrid || qt2.frequency == 0))
      establishBaseline = true;
    ts = establishBaseline ? 0 : t_extr - t_saved[which];
    t_saved[which] = t_extr;

    consoleOut("extracted time = " + String(t_extr) + "  the timespan = " + String(ts));

    int increment = 10; // offset to the next energy value
    int btc = 6; // amount of bytes
    int offst = 74; // this is incremented with 10
    if(Inv_Prop[which].invType == 2) { offst = 100; increment = 8; btc = 8; } // for the DS3 we have different offset/increment
    
    float en_extr = 0;
    float en_incr = 0;
    float en_incr_total = 0;
    float power = 0;

    for(int x = 0; x < 4; x++ ) 
    {   
         if(Inv_Prop[which].conPanels[x]) { // is this panel connected ? otherwise skip

         consoleOut(" * * * decoding panel " + String(x) + " * * * ");           

            en_old[x] = en_saved[which][x]; // en_new (per inverter per panel needs to be global
            
            consoleOut(" * decoding panel " + String(x) + " * en_old " + String(en_old[x]) );

            en_extr = Inv_Prop[which].invType == 3 ? (float)qt2.energy[x] :
                extractValue(offst+x*increment, btc, 1, 0, s_d); // offset 74 todays module energy channel 0

            if (Inv_Prop[which].invType == 3) {
              en_saved[which][x] = en_extr / QT2_ENERGY_COUNTS_PER_WH; // DC counter scale; grid export remains unverified.
            } else if ( Inv_Prop[which].invType == 2) {
              en_saved[which][x] = (en_extr / (float)1000 /100) * 1.66; //[Wh]
            } else {
              en_saved[which][x] = (en_extr * 8.311F / (float)3600); //[Wh]
            }

            consoleOut("en_extr " + String(en_extr) + "  en_saved " + String(en_saved[which][x]) );
           
            en_incr = establishBaseline ? 0 : en_saved[which][x] - en_old[x];
            // Counter discontinuities establish a new panel baseline rather
            // than subtracting energy or inventing negative power.
            if (en_incr < 0) en_incr = 0;

            en_incr_total += en_incr; //totalize the energy increase for this poll
            
            power = ts > 0 ? en_incr / ts * (float)3600 : 0; //[W]
            Inv_Data[which].power[x] = round1(power);
            total_pwr += power;
            
            yield();
                if (establishBaseline) consoleOut("established first energy/time baseline");
                consoleOut("en_incr " + String(en_incr) + "  power " + String(power) );
     
        } else {
            consoleOut("no panel connected " + String(x));
        }
    }           
    Inv_Data[which].en_total += en_incr_total; // stack the increase
    energyRecordDelta(which, en_incr_total);
    Inv_Data[which].pw_total = total_pwr;
     yield();
  
       consoleOut("total energy increase: " + String(en_incr_total) + "\n");
       consoleOut("total energy stacked in Inv_Data[which].en_total: " + String(Inv_Data[which].en_total) + "\n");
  
    return 0;
}       

float extractValue(uint8_t startPosition, uint8_t valueLength, float valueSlope, float valueOffset, char toDecode[CC2530_MAX_SERIAL_BUFFER_SIZE])
    {
    char tempMsgBuffer[64] = {0};
    yield();
    
    strncpy(tempMsgBuffer, toDecode + startPosition, valueLength);
    yield();
    return (valueSlope * (float)strtol(tempMsgBuffer, 0, 16)) + valueOffset;
}
