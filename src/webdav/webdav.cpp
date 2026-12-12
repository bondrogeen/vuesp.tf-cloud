#include "./webdav.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <FS.h>
#include <SDFS.h>

#include "../const/features.h"
#include "../init/init.h"
#include "../sd/sd.h"
#include "../files/storage.h"

namespace {

constexpr uint16_t kPort = 8080;
constexpr uint32_t kHeaderTimeoutMs = 3000;
constexpr uint32_t kBodyTimeoutMs = 15000;

WiFiServer davServer(kPort);

String base64Encode(const String& input) {
  static const char table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String out;
  uint32_t value = 0;
  uint8_t bits = 0;
  for (size_t i = 0; i < input.length(); i++) {
    value = (value << 8) | (uint8_t)input[i];
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out += table[(value >> bits) & 0x3F];
    }
  }
  if (bits > 0) out += table[(value << (6 - bits)) & 0x3F];
  while (out.length() % 4) out += '=';
  return out;
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

String urlDecode(const String& input) {
  String out;
  for (size_t i = 0; i < input.length(); i++) {
    const char c = input[i];
    if (c == '%' && i + 2 < input.length()) {
      const int hi = hexDigit(input[i + 1]);
      const int lo = hexDigit(input[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out += (char)((hi << 4) | lo);
        i += 2;
        continue;
      }
    }
    out += (c == '+') ? ' ' : c;
  }
  return out;
}

String normalizePath(const String& input) {
  String path = input;
  const int scheme = path.indexOf("://");
  if (scheme >= 0) {
    const int slash = path.indexOf('/', scheme + 3);
    path = slash >= 0 ? path.substring(slash) : String("/");
  }
  return storage::normalizePath(path);
}

String xmlEscape(const String& input) {
  String out;
  for (size_t i = 0; i < input.length(); i++) {
    const char c = input[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

bool authorized(const String& header) {
  if (!settings.authMode) return true;
  const String expected =
      "Basic " + base64Encode(String(settings.authLogin) + ":" + String(settings.authPass));
  return header == expected;
}

void sendHeaders(WiFiClient& client, int code, const char* reason, const char* type,
                 uint32_t len, bool chunked, const char* extra = nullptr) {
  client.printf("HTTP/1.1 %d %s\r\n", code, reason);
  client.print("DAV: 1,2\r\n");
  client.print("Connection: close\r\n");
  if (type) client.printf("Content-Type: %s\r\n", type);
  if (chunked) client.print("Transfer-Encoding: chunked\r\n");
  else client.printf("Content-Length: %u\r\n", (unsigned)len);
  if (extra) client.print(extra);
  client.print("\r\n");
}

void sendError(WiFiClient& client, int code, const char* reason, const char* extra = nullptr) {
  sendHeaders(client, code, reason, "text/plain", 0, false, extra);
}

void sendChunk(WiFiClient& client, const String& data) {
  if (!data.length()) return;
  client.printf("%X\r\n", (unsigned)data.length());
  client.print(data);
  client.print("\r\n");
}

String propXml(const String& path, fs::File& file, bool isDir) {
  String xml = "<D:response><D:href>";
  xml += xmlEscape(path);
  xml += "</D:href><D:propstat><D:status>HTTP/1.1 200 OK</D:status><D:prop>";
  xml += "<D:getlastmodified>Fri, 01 Jan 2021 00:00:00 GMT</D:getlastmodified>";
  xml += "<D:getcontentlength>";
  xml += String((unsigned long)(isDir ? 0 : file.size()));
  xml += "</D:getcontentlength><D:resourcetype>";
  if (isDir) xml += "<D:collection/>";
  xml += "</D:resourcetype></D:prop></D:propstat></D:response>";
  return xml;
}

void handlePropfind(WiFiClient& client, const String& path, bool depthOne) {
  fs::File root = SDFS.open(path, "r");
  if (!root) {
    sendError(client, 404, "Not Found");
    return;
  }

  const bool isDir = root.isDirectory();
  sendHeaders(client, 207, "Multi-Status", "application/xml; charset=utf-8", 0, true);
  sendChunk(client, "<?xml version=\"1.0\" encoding=\"utf-8\"?><D:multistatus xmlns:D=\"DAV:\">");
  sendChunk(client, propXml(path, root, isDir));

  if (isDir && depthOne) {
    fs::File entry = root.openNextFile();
    while (entry) {
      String name = entry.name();
      const int slash = name.lastIndexOf('/');
      if (slash >= 0) name = name.substring(slash + 1);
      if (name == ".vuesp") {
        entry.close();
        entry = root.openNextFile();
        continue;
      }
      String child = path;
      if (!child.endsWith("/")) child += "/";
      child += name;
      sendChunk(client, propXml(child, entry, entry.isDirectory()));
      entry.close();
      entry = root.openNextFile();
    }
  }

  root.close();
  sendChunk(client, "</D:multistatus>");
  client.print("0\r\n\r\n");
}

void handleGet(WiFiClient& client, const String& path, bool head) {
  fs::File file = SDFS.open(path, "r");
  if (!file || file.isDirectory()) {
    if (file) file.close();
    sendError(client, 404, "Not Found");
    return;
  }

  const uint32_t len = (uint32_t)file.size();
  sendHeaders(client, 200, "OK", "application/octet-stream", len, false);
  if (!head) {
    uint8_t buffer[512];
    while (file.available() && client.connected()) {
      const size_t got = file.read(buffer, sizeof(buffer));
      if (!got) break;
      client.write(buffer, got);
      yield();
    }
  }
  file.close();
}

void handlePut(WiFiClient& client, const String& path, uint32_t contentLength) {
  const int slash = path.lastIndexOf('/');
  storage::ensureDir(SDFS, slash > 0 ? path.substring(0, slash) : String("/"));

  if (SDFS.exists(path)) {
    fs::File old = SDFS.open(path, "r");
    if (old && old.isDirectory()) {
      old.close();
      sendError(client, 409, "Conflict");
      return;
    }
    if (old) old.close();
    SDFS.remove(path);
  }

  fs::File file = SDFS.open(path, "w");
  if (!file) {
    sendError(client, 500, "Internal Server Error");
    return;
  }

  uint8_t buffer[512];
  uint32_t remaining = contentLength;
  uint32_t last = millis();
  while (remaining > 0 && client.connected()) {
    const int available = client.available();
    if (available <= 0) {
      if (millis() - last > kBodyTimeoutMs) break;
      delay(1);
      continue;
    }
    size_t want = (size_t)available;
    if (want > sizeof(buffer)) want = sizeof(buffer);
    if (want > remaining) want = remaining;
    const size_t got = client.read(buffer, want);
    if (!got) continue;
    if (file.write(buffer, got) != got) break;
    remaining -= got;
    last = millis();
    yield();
  }
  file.close();
  sdMarkDirty();

  if (remaining == 0) sendHeaders(client, 201, "Created", nullptr, 0, false);
  else sendError(client, 500, "Internal Server Error");
}

void handleDelete(WiFiClient& client, const String& path) {
  fs::File file = SDFS.open(path, "r");
  if (!file) {
    sendError(client, 404, "Not Found");
    return;
  }
  const bool isDir = file.isDirectory();
  file.close();
  const bool ok = isDir ? SDFS.rmdir(path) : SDFS.remove(path);
  sdMarkDirty();
  if (ok) sendHeaders(client, 204, "No Content", nullptr, 0, false);
  else sendError(client, 500, "Internal Server Error");
}

void handleMkcol(WiFiClient& client, const String& path) {
  if (SDFS.exists(path)) {
    sendError(client, 405, "Method Not Allowed");
    return;
  }
  storage::ensureDir(SDFS, path);
  sdMarkDirty();
  if (SDFS.exists(path)) sendHeaders(client, 201, "Created", nullptr, 0, false);
  else sendError(client, 409, "Conflict");
}

void handleMove(WiFiClient& client, const String& from, const String& destination) {
  const String to = normalizePath(destination);
  if (!to.length()) {
    sendError(client, 400, "Bad Request");
    return;
  }
  if (!SDFS.exists(from)) {
    sendError(client, 404, "Not Found");
    return;
  }
  if (SDFS.exists(to)) {
    sendError(client, 412, "Precondition Failed");
    return;
  }
  sdMarkDirty();
  if (SDFS.rename(from, to)) sendHeaders(client, 201, "Created", nullptr, 0, false);
  else sendError(client, 500, "Internal Server Error");
}

void handleLock(WiFiClient& client) {
  static const char body[] =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
      "<D:prop xmlns:D=\"DAV:\"><D:lockdiscovery><D:activelock>"
      "<D:locktype><D:write/></D:locktype><D:lockscope><D:exclusive/></D:lockscope>"
      "<D:depth>infinity</D:depth><D:owner/></D:activelock></D:lockdiscovery></D:prop>";
  sendHeaders(client, 200, "OK", "application/xml; charset=utf-8", strlen(body), false,
              "Lock-Token: <urn:uuid:00000000-0000-0000-0000-000000000001>\r\n");
  client.print(body);
}

void handleClient(WiFiClient& client) {
  client.setTimeout(kHeaderTimeoutMs);
  String requestLine = client.readStringUntil('\n');
  requestLine.trim();
  if (!requestLine.length()) return;

  const int firstSpace = requestLine.indexOf(' ');
  const int secondSpace = requestLine.indexOf(' ', firstSpace + 1);
  if (firstSpace < 0 || secondSpace < 0) {
    sendError(client, 400, "Bad Request");
    return;
  }

  const String method = requestLine.substring(0, firstSpace);
  const String target = normalizePath(urlDecode(requestLine.substring(firstSpace + 1, secondSpace)));

  String authorization;
  String destination;
  String depth;
  String expect;
  uint32_t contentLength = 0;

  while (true) {
    String line = client.readStringUntil('\n');
    if (!line.length() || line == "\r") break;
    line.trim();
    if (line.startsWith("Authorization:")) {
      authorization = line.substring(14);
      authorization.trim();
    } else if (line.startsWith("Destination:")) {
      destination = line.substring(12);
      destination.trim();
    } else if (line.startsWith("Depth:")) {
      depth = line.substring(6);
      depth.trim();
    } else if (line.startsWith("Expect:")) {
      expect = line.substring(7);
      expect.toLowerCase();
    } else if (line.startsWith("Content-Length:")) {
      contentLength = (uint32_t)line.substring(15).toInt();
    }
  }

  if (!authorized(authorization)) {
    sendError(client, 401, "Unauthorized", "WWW-Authenticate: Basic realm=\"vuesp\"\r\n");
    return;
  }

  if (method == "OPTIONS") {
    sendHeaders(client, 200, "OK", nullptr, 0, false,
                "Allow: OPTIONS, GET, HEAD, PUT, DELETE, PROPFIND, MKCOL, MOVE, LOCK, UNLOCK\r\n");
    return;
  }

  if (method == "LOCK") {
    handleLock(client);
    return;
  }

  if (method == "UNLOCK") {
    sendHeaders(client, 204, "No Content", nullptr, 0, false);
    return;
  }

  if (target.indexOf("..") >= 0) {
    sendError(client, 400, "Bad Request");
    return;
  }

  if (expect.indexOf("100-continue") >= 0) {
    client.print("HTTP/1.1 100 Continue\r\n\r\n");
  }

  if (!sdAcquire()) {
    sendError(client, 503, "Service Unavailable");
    return;
  }

  if (method == "PROPFIND") {
    handlePropfind(client, target, depth != "0");
  } else if (method == "GET") {
    handleGet(client, target, false);
  } else if (method == "HEAD") {
    handleGet(client, target, true);
  } else if (method == "PUT") {
    handlePut(client, target, contentLength);
  } else if (method == "DELETE") {
    handleDelete(client, target);
  } else if (method == "MKCOL") {
    handleMkcol(client, target);
  } else if (method == "MOVE") {
    handleMove(client, target, destination);
  } else {
    sendError(client, 405, "Method Not Allowed");
  }

  sdRelease();
}

}  // namespace

void setupWebDav() {
  davServer.begin();
  davServer.setNoDelay(true);
#if VUESP_LOG_LEVEL >= 2
  Serial.println("[webdav] port 8080");
#endif
}

void loopWebDav(uint32_t now) {
  (void)now;
  if (!davServer.hasClient()) return;
  WiFiClient client = davServer.available();
  if (!client) return;
  handleClient(client);
  client.stop();
  yield();
}
