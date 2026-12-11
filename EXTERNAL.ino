// find out if the request comes from inside the network
bool checkRemote(String url) {
//check if the first 9 characters of the router 192.168.0
    if(securityLevel == 0) return false; // never remote
    if ( url.indexOf(WiFi.gatewayIP().toString().substring(0, securityLevel)) == -1 ) return true; else return false;
}

// we come here when an unknown request is done
void handleNotFound(AsyncWebServerRequest *request) {
  
bool intern = false;
if(!checkRemote( request->client()->remoteIP().toString()) ) intern = true;

// **************************************************************************
//             R E S T R I C T E D   A R E A
// **************************************************************************
// access only from inside the network
if ( intern ) {    //DebugPrintln("the request comes from inside the network");
  String serverUrl = request->url().c_str();
  Serial.println("serverUrl = " + serverUrl);             

//  if ( serverUrl.indexOf("/CONSOLE")>-1 ) {
//    request->send_P(200, "text/html", CONSOLE_HTML);
//  }
//  if ( serverUrl.indexOf("/MENU")>-1 ) {
//  Serial.println("requestUrl = " + request->url() ); // can we use this
//  loginBoth(request, "admin");
//  toSend = FPSTR(HTML_HEAD);
//  toSend += FPSTR(MENUPAGE);
//  request->send(200, "text/html", toSend);
//  }

  //say we have a request <ip of ecu>/TROTTLE?inv=1&val=500
  //say we have a request ip_of_ecu/TROTTLE0=300
  if ( serverUrl.indexOf("/api/throttle") == 0)
  {

    int Invert = request->arg("inv").toInt();
    int throtVal = request->arg("val").toInt();

    Serial.println("inv = " + String(Invert));
    Serial.println("val = " + String(throtVal));
    if(Invert >= inverterCount || Invert < 0 || throtVal > 700 || throtVal < 20 )
    {
      request->send ( 200, "text/plain", "invalid value(s)" );
      return; 
    }
    if (!inverterSupportsThrottle(Invert)) {
      request->send(400, "text/plain", "Output limiting is not supported for this inverter model");
      return;
    }
    if (!operations.submit(Job::Limit, Invert, throtVal))
      return request->send(409, "text/plain", "ECU busy");
    String term = "attempt throttling inverter " + String(Invert) + " to " + String(throtVal);
    request->send ( 200, "text/plain", term );
    return;
  }
  
  if ( serverUrl.indexOf("/api/poll/") == 0)
  {
      if(Polling)
      {
         request->send ( 200, "text/plain", "polling is automatic, skipping" ); //zend bevestiging
         return; 
      }
      if( diagNose != 0 ) consoleOut(F("handleNotFound found POLL="));
      int inv = serverUrl.substring(String("/api/poll/").length()).toInt();
      //DebugPrintln("inv= " + String(inv));
      String teZenden = "polling inverternr " + String(inv);
      if(inv > inverterCount-1 || zigbeeUp != 1) {
          String teZenden="ERROR " + serverUrl + " zigbee down or inverter not exists !";
          request->send ( 200, "text/plain", teZenden ); 
          return;
      }               
                  
     if (!operations.submit(Job::Poll, inv)) return request->send(409, "text/plain", "ECU busy");
     teZenden = "polled inverter " + String(inv);
     request->send ( 200, "text/plain", teZenden ); 
     return;
     }

     // if we are here, no valid api was found    
     request->send ( 200, "text/plain", "ERROR this link is invalid, go back <--" );//send not found message
     }             
    else 
     { // not intern
      //DebugPrint("\t\t\t\t unauthorized, not from inside the network : ");
      request->send ( 200, "text/plain", "ERROR you are not authorised, go back <--" );//send not found message
     }
}
