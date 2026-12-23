#ifndef PRIMUS_KV_H
#define PRIMUS_KV_H

#if defined(PRIMUS_BOARD) && !defined(GAGGIMATE_SIM)

#include <Arduino.h>
#include <Preferences.h>
#include <display/core/utils.h>
#include <vector>

template <typename T> struct PreferencesCodec;

namespace primus_kv {
static constexpr const char *KV_PATH = "/gm_settings.json";
void loadFromFs();
bool flushToFs();
bool isReady();
bool hasKey(const char *key);
int getInt(const char *key, int def);
void putInt(const char *key, int val);
unsigned long getULong(const char *key, unsigned long def);
void putULong(const char *key, unsigned long val);
bool getBool(const char *key, bool def);
void putBool(const char *key, bool val);
float getFloat(const char *key, float def);
void putFloat(const char *key, float val);
double getDouble(const char *key, double def);
void putDouble(const char *key, double val);
String getString(const char *key, const String &def);
void putString(const char *key, const String &val);
} // namespace primus_kv

template <> struct PreferencesCodec<int> {
    static int read(Preferences &, const char *key, const int &def) { return primus_kv::getInt(key, def); }
    static void write(Preferences &, const char *key, const int &value) { primus_kv::putInt(key, value); }
};

template <> struct PreferencesCodec<unsigned long> {
    static unsigned long read(Preferences &, const char *key, const unsigned long &def) {
        return primus_kv::getULong(key, def);
    }
    static void write(Preferences &, const char *key, const unsigned long &value) { primus_kv::putULong(key, value); }
};

template <> struct PreferencesCodec<bool> {
    static bool read(Preferences &, const char *key, const bool &def) { return primus_kv::getBool(key, def); }
    static void write(Preferences &, const char *key, const bool &value) { primus_kv::putBool(key, value); }
};

template <> struct PreferencesCodec<float> {
    static float read(Preferences &, const char *key, const float &def) { return primus_kv::getFloat(key, def); }
    static void write(Preferences &, const char *key, const float &value) { primus_kv::putFloat(key, value); }
};

template <> struct PreferencesCodec<double> {
    static double read(Preferences &, const char *key, const double &def) { return primus_kv::getDouble(key, def); }
    static void write(Preferences &, const char *key, const double &value) { primus_kv::putDouble(key, value); }
};

template <> struct PreferencesCodec<String> {
    static String read(Preferences &, const char *key, const String &def) { return primus_kv::getString(key, def); }
    static void write(Preferences &, const char *key, const String &value) { primus_kv::putString(key, value); }
};

template <> struct PreferencesCodec<std::vector<String>> {
    static std::vector<String> read(Preferences &, const char *key, const std::vector<String> &def) {
        if (!primus_kv::hasKey(key))
            return def;
        return explode(primus_kv::getString(key, ""), ',');
    }
    static void write(Preferences &, const char *key, const std::vector<String> &value) {
        primus_kv::putString(key, implode(value, ","));
    }
};

#endif // PRIMUS_BOARD && !GAGGIMATE_SIM

#endif // PRIMUS_KV_H
