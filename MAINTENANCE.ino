void maintenanceQueue(AsyncWebServerRequest *request, MaintenanceJob job) {
  if (!settingsAuthorized(request)) return;
  if (job == MaintenanceJob::Firmware) {
    if (!esp_ota_get_next_update_partition(nullptr))
      return request->send(409, "text/plain", "OTA unavailable on this partition layout");
    if (!request->hasHeader("X-ECU-Prepare"))
      return request->send(400, "text/plain", "Missing firmware preparation header");
  }
  if (!maintenance.enqueue(request, job))
    request->send(409, "text/plain", "Another maintenance request is active.");
}

bool checkpointIfNeeded(String &message) {
  bool hasEnergy = retiredToday > 0;
  for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
    hasEnergy = hasEnergy || energyTodayWh[i] > 0;
  return !hasEnergy || energySaveTodayCheckpoint(message);
}

void maintenanceLoop() {
  MaintenanceJob job;
  bool timeout;
  auto request = maintenance.next(job, timeout);
  if (!request) return;
  if (timeout) {
    request->send(503, "text/plain", "Timed out waiting for the current operation. Nothing was changed.");
    return;
  }
  String message;
  if (job == MaintenanceJob::Restore) {
    settingsReceive(request.get(), true);
  } else if (job == MaintenanceJob::Save) {
    if (energySaveTodayCheckpoint(message)) request->redirect("/energy?status=saved");
    else request->send(409, "text/plain", message);
  } else {
    bool save = !request->hasParam("saveToday") || request->getParam("saveToday")->value() != "0";
    if (!save || checkpointIfNeeded(message)) {
      char id[17];
      snprintf(id, sizeof(id), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
      maintenance.prepare(id);
      request->send(200, "text/plain", id);
      return;
    }
    request->send(500, "text/plain", message);
  }
  maintenance.finish();
}
