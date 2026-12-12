#include "./storage_web.h"

#include <LittleFS.h>
#include <SD.h>
#include <SDFS.h>

#include "../sd/sd.h"
#include "../webserver/webserver.h"

#include "../files/storage.h"

namespace {

void noCache(AsyncWebServerResponse* response) {
  response->addHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
  response->addHeader("Pragma", "no-cache");
  response->addHeader("Expires", "0");
}

void sendEmptyList(AsyncWebServerRequest* request) {
  AsyncWebServerResponse* response = request->beginResponse(200, "application/json", "[]");
  noCache(response);
  request->send(response);
}

void sendBusy(AsyncWebServerRequest* request) {
  request->send(503, RES_TYPE_JSON, "{\"state\":false,\"busy\":true}");
}

// SDFS.exists() is not reliable for directories on this card, so probe the
// entry itself before creating or deleting it.
bool sdEntryOpen(const String& path, bool& isDir) {
  fs::File entry = SDFS.open(path, "r");
  if (!entry) return false;
  isDir = entry.isDirectory();
  entry.close();
  return true;
}

}  // namespace

void onSdPassive(AsyncWebServerRequest* request) {
  const bool on = request->hasParam("on") && request->getParam("on")->value() == "1";
  sdSetPassive(on);

  AsyncResponseStream* response = request->beginResponseStream("application/json");
  response->printf("{\"state\":true,\"passive\":%s}", on ? "true" : "false");
  noCache(response);
  request->send(response);
}

void onSdInfo(AsyncWebServerRequest* request) {
  const bool busy = sdHostBusy();
  const bool acquired = sdAcquire();
  uint64_t total = 0;
  uint64_t used = 0;
  const bool ready = acquired && sdReadInfo(total, used);

  AsyncResponseStream* response = request->beginResponseStream("application/json");
  response->printf(
      "{\"state\":true,\"ready\":%s,\"busy\":%s,\"mounted\":%s,\"passive\":%s,\"cs\":%u,"
      "\"sense\":%u,\"total\":%llu,\"used\":%llu}",
      ready ? "true" : "false", busy ? "true" : "false", sdIsMounted() ? "true" : "false",
      sdIsPassive() ? "true" : "false", (unsigned)sdCsPin(), (unsigned)sdSensePin(),
      (unsigned long long)total, (unsigned long long)used);
  noCache(response);
  request->send(response);
  if (acquired) sdRelease();
}

void onSdList(AsyncWebServerRequest* request) {
  if (!sdAcquire()) {
    sendEmptyList(request);
    return;
  }

  const String path = storage::normalizePath(request->hasParam("path") ? request->getParam("path")->value() : "/");
  fs::File dir = SDFS.open(path, "r");
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    sendEmptyList(request);
    sdRelease();
    return;
  }

  AsyncResponseStream* response = request->beginResponseStream("application/json");
  response->print("[");
  bool first = true;
  fs::File entry = dir.openNextFile();
  while (entry) {
    String name = entry.name();
    const int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (name == ".vuesp") {
      entry.close();
      entry = dir.openNextFile();
      continue;
    }
    if (!first) response->print(",");
    first = false;
    response->printf("{\"name\":\"%s\",\"size\":%u,\"isDir\":%s,\"isFile\":%s}",
                     storage::jsonEscape(name).c_str(), (unsigned)entry.size(),
                     entry.isDirectory() ? "true" : "false",
                     entry.isDirectory() ? "false" : "true");
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
  response->print("]");
  noCache(response);
  request->send(response);
  sdRelease();
}

void onSdRequest(AsyncWebServerRequest* request) {
  const uint8_t method = request->method();
  if (request->hasParam("file")) {
    if (!sdAcquire()) return sendBusy(request);

    const String path = storage::normalizePath(request->getParam("file")->value());
    if (method == HTTP_GET && SDFS.exists(path)) {
      request->send(SDFS, path, String(), true);
      request->onDisconnect([]() { sdRelease(); });
      return;
    }
    if (method == HTTP_DELETE) {
      bool isDir = false;
      if (sdEntryOpen(path, isDir)) {
        const bool recursive = request->hasParam("recursive") && request->getParam("recursive")->value() == "1";
        const bool removed = recursive && isDir ? storage::removeTree(SDFS, path)
                                                : (isDir ? SDFS.rmdir(path) : SDFS.remove(path));
        sdMarkDirty();
        sdRelease();
        return request->send(200, RES_TYPE_JSON, status(removed ? 1 : 0));
      }
    }
    sdRelease();
  }
  if (method == HTTP_POST) {
    if (request->_tempObject == (void*)2) return sendBusy(request);
    return request->send(200, RES_TYPE_JSON, status(1));
  }
  request->send(404, RES_TYPE_JSON, status(0));
}

namespace {

bool sdUploadActive = false;
uint32_t sdUploadSeq = 0;

}  // namespace

void onSdUpload(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len,
                bool final) {
  // Several file parts can arrive in one multipart request. Reset the state
  // at the start of every part; only a hard error blocks the remaining ones.
  if (request->_tempObject == (void*)2) return;
  if (index == 0) request->_tempObject = nullptr;

  progress.size += len;
  progress.status = !index ? 1 : 2;

  if (!index) {
    progress.size = 0;
    progress.length = request->contentLength();
    if (!sdAcquire()) {
      request->_tempObject = (void*)2;
      return;
    }

    const String path = storage::normalizePath(filename);
    storage::ensureDir(SDFS, path.substring(0, path.lastIndexOf('/')));
    if (request->_tempFile) request->_tempFile.close();
    request->_tempFile = SDFS.open(path, "w");
    if (!request->_tempFile) {
      sdRelease();
      request->_tempObject = (void*)2;
      return;
    }

    sdUploadActive = true;
    const uint32_t seq = ++sdUploadSeq;
    request->onDisconnect([seq]() {
      if (seq != sdUploadSeq || !sdUploadActive) return;
      sdUploadActive = false;
      sdRelease();
    });
  }

  if (len && request->_tempFile) request->_tempFile.write(data, len);

  if (final) {
    if (request->_tempFile) request->_tempFile.close();
    sdMarkDirty();
    if (sdUploadActive) {
      sdUploadActive = false;
      sdRelease();
    }
    request->_tempObject = (void*)3;
  }
  sendProgress(final);
}

void onSdMkdir(AsyncWebServerRequest* request) {
  if (!request->hasParam("path")) return request->send(400, RES_TYPE_JSON, status(0));
  if (!sdAcquire()) return sendBusy(request);

  const String path = storage::normalizePath(request->getParam("path")->value());
  bool exists = false;
  sdEntryOpen(path, exists);
  if (exists) {
    sdRelease();
    return request->send(200, RES_TYPE_JSON, status(0));
  }

  const int slash = path.lastIndexOf('/');
  if (slash > 0) storage::ensureDir(SDFS, path.substring(0, slash));
  const bool ok = SDFS.mkdir(path);
  sdMarkDirty();
  sdRelease();
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onSdRename(AsyncWebServerRequest* request) {
  if (!request->hasParam("from") || !request->hasParam("to"))
    return request->send(400, RES_TYPE_JSON, status(0));
  if (!sdAcquire()) return sendBusy(request);

  const String from = storage::normalizePath(request->getParam("from")->value());
  const String to = storage::normalizePath(request->getParam("to")->value());
  const bool ok = SDFS.rename(from, to);
  sdMarkDirty();
  sdRelease();
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onSdFormat(AsyncWebServerRequest* request) {
  if (!sdAcquire()) return sendBusy(request);
  const bool fat32 = request->hasParam("fat") && request->getParam("fat")->value() == "32";
  const bool ok = sdFormat(fat32 ? 32 : 16);
  sdRelease();
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onCopyFile(AsyncWebServerRequest* request) {
  if (!request->hasParam("from") || !request->hasParam("to") || !request->hasParam("file") ||
      !request->hasParam("dir"))
    return request->send(400, RES_TYPE_JSON, status(0));

  const String from = request->getParam("from")->value();
  const String to = request->getParam("to")->value();
  if (from == to) return request->send(400, RES_TYPE_JSON, status(0));

  if (!sdAcquire()) return sendBusy(request);

  const String file = storage::normalizePath(request->getParam("file")->value());
  const String dir = storage::normalizePath(request->getParam("dir")->value());
  bool ok = false;
  if (from == "fs" && to == "sd") {
    ok = storage::copyTree(LittleFS, SDFS, file, dir);
  } else if (from == "sd" && to == "fs") {
    ok = storage::copyTree(SDFS, LittleFS, file, dir);
  }
  sdMarkDirty();
  sdRelease();
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}
