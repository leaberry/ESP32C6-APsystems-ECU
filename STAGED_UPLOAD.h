#pragma once

// ESPAsyncWebServer runs these callbacks on the AsyncTCP task and frees
// _tempObject on disconnect. Only the owning request may touch the file.
class StagedUpload {
  struct Progress {
    size_t bytes;
    int error;
    bool final;
  };
  AsyncWebServerRequest *owner = nullptr;
  File file;
  const char *path = nullptr;

public:
  bool busy() const { return owner != nullptr; }

  void discard(AsyncWebServerRequest *request) {
    if (owner != request) return;
    file.close();
    if (SPIFFS.exists(path)) SPIFFS.remove(path);
    owner = nullptr;
  }

  void chunk(AsyncWebServerRequest *request, const char *temp, size_t limit,
             bool named, size_t index, uint8_t *data, size_t len, bool final) {
    auto p = static_cast<Progress *>(request->_tempObject);
    if (!p) {
      p = static_cast<Progress *>(calloc(1, sizeof(Progress)));
      if (!p) return;
      request->_tempObject = p;
      if (!named || index) { p->error = 400; return; }
      if (owner) { p->error = 409; return; }
      owner = request;
      path = temp;
      request->onDisconnect([this,request](){ discard(request); });
      file = SPIFFS.open(path, "w");
      if (!file) p->error = 500;
    } else if (!index && !p->error) p->error = 400;
    if (p->error || request != owner) return;
    if (p->final || index != p->bytes) { p->error = 400; return; }
    if (index > limit || len > limit - index) { p->error = 413; return; }
    if (len && file.write(data, len) != len) { p->error = 500; return; }
    p->bytes += len;
    if (final) {
      file.close();
      File check = SPIFFS.open(path, "r");
      p->final = check && check.size() == p->bytes;
      if (!p->final) p->error = 500;
      check.close();
    }
  }

  int status(AsyncWebServerRequest *request) const {
    auto p = static_cast<Progress *>(request->_tempObject);
    if (p && p->error) return p->error;
    return owner == request && p && p->final ? 200 : 400;
  }
};
