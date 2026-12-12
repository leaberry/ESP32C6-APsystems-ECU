// Debounce and measure the press in loop(). The ISR only signals it.
 IRAM_ATTR void isr() {
 buttonPending = true;
 }

void buttonPressed() {
  int val = 0;
  detachInterrupt(knop); // prevent interrupts during the isr
  Serial.println("interrupt");
  unsigned long starttime = millis(); // save the current time in currentMillis
  unsigned long endtime = millis();
    while (endtime - starttime  <= 50) 
    {
      endtime = millis();
    }
  val = digitalRead(knop);
  if (val == 1) { // means the button is released
    attachInterrupt(digitalPinToInterrupt(knop), isr, FALLING);
    return; // jump out, the button is high so it was a coincidence
  }
   digitalWrite(led_onb, HIGH); // led on
   Serial.println("button still pressed, so not accidentally");
      while (endtime - starttime  <= 500) {
      endtime = millis();
      }
      digitalWrite(led_onb, LOW); // led off
      while (endtime - starttime  <= 1500) 
      {
      endtime = millis();
      }  
  val = digitalRead(knop);
  if (val == 0)  // still pressed
  { 
     Serial.println("button still pressed");
     while (endtime - starttime  <= 6000)
     { 
     endtime = millis();
     }
     val = digitalRead(knop);
     if (val == 1) // means the button is released
         { 
           attachInterrupt(digitalPinToInterrupt(knop), isr, FALLING);
           return; // jump out, the button is high so it was a clumpsiness
         }
     digitalWrite(led_onb, HIGH);
     while (endtime - starttime  <= 9000)
     { 
         endtime = millis();
     }
           
         digitalWrite(led_onb, LOW);
         val = digitalRead(knop);
         if (val == 0) // still pressed
         { 
               Serial.println(F("button still pressed, open accesspoint"));
               setupRequested = true;
               return;
                      
          }
          else 
          {
              Serial.println("button finally released, reboot");
              ESP.restart(); // reboot
          }
  } 
 else 
  { //
     attachInterrupt(digitalPinToInterrupt(knop), isr, FALLING);  
 }
}
