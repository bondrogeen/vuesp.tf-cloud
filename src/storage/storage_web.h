#ifndef VUESP_STORAGE_WEB_H
#define VUESP_STORAGE_WEB_H

#include <ESPAsyncWebServer.h>

// BTT TF Cloud overlay on top of the base /fs API: the shared card bus,
// printer CS sense and the external-reader (host) mode.
void onSdPassive(AsyncWebServerRequest* request);
void onSdInfo(AsyncWebServerRequest* request);
void onSdList(AsyncWebServerRequest* request);
void onSdRequest(AsyncWebServerRequest* request);
void onSdUpload(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len,
                bool final);
void onSdMkdir(AsyncWebServerRequest* request);
void onSdRename(AsyncWebServerRequest* request);
void onSdFormat(AsyncWebServerRequest* request);
void onCopyFile(AsyncWebServerRequest* request);

#endif
