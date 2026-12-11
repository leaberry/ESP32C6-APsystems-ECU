void receiveStagedUpload(AsyncWebServerRequest *request, String filename, size_t index,
                         uint8_t *data, size_t len, bool final) {
  if (!request->authenticate("admin", pswd)) return;
  bool grid = request->url() == "/grid-profile/upload";
  stagedUpload.chunk(request, grid ? GRID_STAGE : ENERGY_HISTORY_RESTORE_FILE,
                     grid ? 32768 : SPIFFS.totalBytes(), !filename.isEmpty(), index, data, len, final);
}

void finishStagedUpload(AsyncWebServerRequest *request) {
  if (!request->authenticate("admin", pswd)) return request->requestAuthentication();
  int status = stagedUpload.status(request);
  const bool grid = request->url() == "/grid-profile/upload";
  String message = "Upload incomplete. Select one file and retry.";
  if (status == 200) {
    RosterEdit edit;
    if (!edit.acquired) status = 409;
    else if (!grid) {
      if (!energyRestoreUploadFinish(message)) status = 400;
    } else if (!gridProfileValidateFile(GRID_STAGE)) {
      message = "Expected invdriver.gridprofile/v1 with at least one point.";
      status = 400;
    } else if (!activateFile(GRID_PROFILE_FILE, GRID_STAGE)) status = 500;
    else gridSetStatus(F("Profile uploaded. Read the current settings before applying."));
  }
  stagedUpload.discard(request);
  if (status == 409) message = "ECU busy. Retry the upload shortly.";
  if (status == 413) message = "File exceeds the upload limit.";
  if (status == 500) message = "Storage error. Check free space and retry.";
  if (status != 200) return request->send(status, "text/plain", message);
  if (grid) request->redirect("/grid-profile");
  else request->redirect("/energy?status=restored");
}
