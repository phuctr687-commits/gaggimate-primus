#ifndef PRIMUS_WEBUI_H
#define PRIMUS_WEBUI_H

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

class Controller;

namespace PrimusWebUI {
void registerRoutes(AsyncWebServer &server, Controller *controller);
void handleSettingsPost(AsyncWebServerRequest *request, Controller *controller, bool profileChanged);
void appendSettingsJson(JsonDocument &doc);
} // namespace PrimusWebUI

#endif // PRIMUS_WEBUI_H
