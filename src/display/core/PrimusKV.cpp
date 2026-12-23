#include "PrimusKV.h"

#if defined(PRIMUS_BOARD) && !defined(GAGGIMATE_SIM)

#include <ArduinoJson.h>
#include <LittleFS.h>

namespace primus_kv {
static JsonDocument g_kvDoc;
static bool g_kvReady = false;
static bool g_kvDirty = false;

void loadFromFs() {
    g_kvDoc.clear();
    g_kvDoc.to<JsonObject>();
    g_kvReady = true;
    g_kvDirty = false;
    if (LittleFS.exists(KV_PATH)) {
        File f = LittleFS.open(KV_PATH, "r");
        if (f) {
            DeserializationError err = deserializeJson(g_kvDoc, f);
            f.close();
            if (err || !g_kvDoc.is<JsonObject>()) {
                g_kvDoc.clear();
                g_kvDoc.to<JsonObject>();
            }
        }
    }
}

bool flushToFs() {
    if (!g_kvReady) {
        return false;
    }
    if (!g_kvDirty) {
        return true;
    }
    File f = LittleFS.open(KV_PATH, "w");
    if (!f) {
        return false;
    }
    const size_t n = serializeJson(g_kvDoc, f);
    f.close();
    if (n > 0) {
        g_kvDirty = false;
        return true;
    }
    return false;
}

bool isReady() { return g_kvReady; }
bool hasKey(const char *key) { return g_kvReady && g_kvDoc[key].is<JsonVariantConst>() && !g_kvDoc[key].isNull(); }
int getInt(const char *key, int def) { return hasKey(key) ? g_kvDoc[key].as<int>() : def; }
void putInt(const char *key, int val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
unsigned long getULong(const char *key, unsigned long def) { return hasKey(key) ? g_kvDoc[key].as<unsigned long>() : def; }
void putULong(const char *key, unsigned long val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
bool getBool(const char *key, bool def) { return hasKey(key) ? g_kvDoc[key].as<bool>() : def; }
void putBool(const char *key, bool val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
float getFloat(const char *key, float def) { return hasKey(key) ? g_kvDoc[key].as<float>() : def; }
void putFloat(const char *key, float val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
double getDouble(const char *key, double def) { return hasKey(key) ? g_kvDoc[key].as<double>() : def; }
void putDouble(const char *key, double val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
String getString(const char *key, const String &def) { return hasKey(key) ? g_kvDoc[key].as<String>() : def; }
void putString(const char *key, const String &val) {
    if (g_kvReady) {
        g_kvDoc[key] = val;
        g_kvDirty = true;
    }
}
} // namespace primus_kv

#endif // PRIMUS_BOARD && !GAGGIMATE_SIM
