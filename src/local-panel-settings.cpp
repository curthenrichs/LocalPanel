/**
 * @file local-panel-settings.cpp
 * @author Curt Henrichs
 * @brief Checks and stores the settings of LocalPanel
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 */

//==============================================================================
//  Libraries
//==============================================================================

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <coredecls.h>
#include <memory>
#include <new>

extern "C" {
#include <user_interface.h>
}

#include "./local-panel-settings.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define SETTINGS_MAGIC                  (0x444E4F4CUL)  // "LOND"
#define SETTINGS_VERSION                (2)             // Raise when local_panel_settings_t changes
#define DATA_MAGIC                      (0x41444E4CUL)  // "LNDA"
#define EEPROM_SIZE                     (1024)          // Always all of it, writing erases what is behind
#define DATA_ADDRESS                    (768)
#define MAX_PORT                        (65535L)
#define ERASE_TIMEOUT                   (2000UL)        // ms

//==============================================================================
//  Data Structure Declaration
//==============================================================================

// The stack has only 4 KB, so the records are kept on the heap

/**
 * What is in the flash
 */
typedef struct _record {
    uint32_t magic;
    uint32_t version;
    local_panel_settings_t settings;
    uint32_t crc;                       //! Over everything before it
} _record_t;

/**
 * What version 1 had in the flash
 */
typedef struct _record_v1 {
    uint32_t magic;
    uint32_t version;
    char ssid[33];
    char wifiPassword[65];
    char setupPassword[64];
    char serverUrl[129];
    bool serverEnabled;
    uint32_t crc;
} _record_v1_t;

typedef struct _data_record {
    uint32_t magic;
    uint32_t size;
    uint8_t bytes[LOCAL_PANEL_DATA_SIZE];
    uint32_t crc;
} _data_record_t;

static_assert(sizeof(_record_t) <= DATA_ADDRESS, "Settings must not reach the data of the sketch");
static_assert(DATA_ADDRESS + sizeof(_data_record_t) <= EEPROM_SIZE, "Data of the sketch must fit");

//==============================================================================
//  Public Constants
//==============================================================================

const local_panel_timezone_t LOCAL_PANEL_TIMEZONES[] = {
    {"US Pacific",      "PST8PDT,M3.2.0,M11.1.0"},
    {"US Arizona",      "MST7"},
    {"US Mountain",     "MST7MDT,M3.2.0,M11.1.0"},
    {"US Central",      "CST6CDT,M3.2.0,M11.1.0"},
    {"US Eastern",      "EST5EDT,M3.2.0,M11.1.0"},
    {"US Alaska",       "AKST9AKDT,M3.2.0,M11.1.0"},
    {"US Hawaii",       "HST10"},
    {"UTC",             "UTC0"},
    {"UK, Ireland",     "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Central Europe",  "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Eastern Europe",  "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"India",           "IST-5:30"},
    {"Japan",           "JST-9"},
    {"Sydney",          "AEST-10AEDT,M10.1.0,M4.1.0/3"},
};
const int LOCAL_PANEL_NUM_TIMEZONES = sizeof(LOCAL_PANEL_TIMEZONES) / sizeof(LOCAL_PANEL_TIMEZONES[0]);

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static uint32_t _recordCrc(const _record_t& record);
static bool _loadVersion1(local_panel_settings_t* settings);
static uint32_t _dataCrc(const _data_record_t& record);
static bool _isPrintable(const char* text);
static void _loadChipNetwork(local_panel_settings_t* settings);
static bool _isHost(const String& host);
static bool _isPort(const String& port);

//==============================================================================
//  Public Function Implementation - Storage
//==============================================================================

bool local_panel_settings_load(local_panel_settings_t* settings) {
    std::unique_ptr<_record_t> record(new _record_t);
    EEPROM.begin(EEPROM_SIZE);
    memcpy((void*)record.get(), EEPROM.getConstDataPtr(), sizeof(_record_t));
    EEPROM.end();

    if (record->magic == SETTINGS_MAGIC && record->version == SETTINGS_VERSION 
            && record->crc == _recordCrc(*record)) {
        *settings = record->settings;
        return true;
    }

    new (settings) local_panel_settings_t(); // Without a copy on the stack
    if (_loadVersion1(settings)) {
        return true;
    }
    _loadChipNetwork(settings);
    return false;
}

bool local_panel_settings_save(const local_panel_settings_t* settings) {
    // Start with zeros, so that the same settings always give the same bytes
    std::unique_ptr<_record_t> record(new _record_t);
    memset((void*)record.get(), 0, sizeof(_record_t));
    record->magic = SETTINGS_MAGIC;
    record->version = SETTINGS_VERSION;
    strlcpy(record->settings.ssid, settings->ssid, sizeof(record->settings.ssid));
    strlcpy(record->settings.wifiPassword, settings->wifiPassword, sizeof(record->settings.wifiPassword));
    strlcpy(record->settings.setupPassword, settings->setupPassword, sizeof(record->settings.setupPassword));
    strlcpy(record->settings.serverUrl, settings->serverUrl, sizeof(record->settings.serverUrl));
    record->settings.serverEnabled = settings->serverEnabled;
    strlcpy(record->settings.serial, settings->serial, sizeof(record->settings.serial));
    strlcpy(record->settings.key, settings->key, sizeof(record->settings.key));
    strlcpy(record->settings.timezone, settings->timezone, sizeof(record->settings.timezone));
    record->crc = _recordCrc(*record);

    EEPROM.begin(EEPROM_SIZE);
    const uint8_t* bytes = (const uint8_t*)record.get();
    for (size_t i = 0; i < sizeof(_record_t); i++) {
        EEPROM.write(i, bytes[i]); // Only counts as a change if the byte is different
    }
    return EEPROM.end();
}

void local_panel_settings_erase() {
    EEPROM.begin(EEPROM_SIZE);
    for (int i = 0; i < EEPROM_SIZE; i++) {
        EEPROM.write(i, 0xFF);
    }
    EEPROM.end();

    struct station_config config;
    memset(&config, 0, sizeof(config));
    WiFi.enableSTA(true); // Otherwise the chip refuses the next calls
    wifi_station_disconnect();
    wifi_station_set_config(&config);

    // While connected, the chip only forgets the network a moment later
    unsigned long start = millis();
    while (millis() - start < ERASE_TIMEOUT) {
        if (wifi_station_get_config_default(&config) && config.ssid[0] == '\0') {
            break;
        }
        delay(10);
    }
}

bool local_panel_data_save(const void* data, size_t size) {
    if (size > LOCAL_PANEL_DATA_SIZE) {
        return false;
    }
    _data_record_t record;
    memset(&record, 0, sizeof(record));
    record.magic = DATA_MAGIC;
    record.size = size;
    memcpy(record.bytes, data, size);
    record.crc = _dataCrc(record);

    EEPROM.begin(EEPROM_SIZE);
    const uint8_t* bytes = (const uint8_t*)&record;
    for (size_t i = 0; i < sizeof(record); i++) {
        EEPROM.write(DATA_ADDRESS + i, bytes[i]);
    }
    return EEPROM.end();
}

bool local_panel_data_load(void* data, size_t size) {
    _data_record_t record;
    EEPROM.begin(EEPROM_SIZE);
    memcpy(&record, EEPROM.getConstDataPtr() + DATA_ADDRESS, sizeof(record));
    EEPROM.end();

    if (record.magic != DATA_MAGIC || record.size != size || size > LOCAL_PANEL_DATA_SIZE 
            || record.crc != _dataCrc(record)) {
        return false;
    }
    memcpy(data, record.bytes, size);
    return true;
}

//==============================================================================
//  Public Function Implementation - Checks
//==============================================================================

const char* local_panel_check_url(const char* input, char* output, size_t outputSize) {
    String url = input;
    url.trim();

    int schemeEnd = url.indexOf("://");
    if (schemeEnd >= 0) {
        String scheme = url.substring(0, schemeEnd);
        if (scheme.equalsIgnoreCase("https")) {
            return "HTTPS is not supported, use http://";
        } else if (!scheme.equalsIgnoreCase("http")) {
            return "The server address must start with http://";
        }
        url = url.substring(schemeEnd + 3);
    }
    if (url.endsWith("/")) {
        url.remove(url.length() - 1);
    }
    if (url.indexOf('/') >= 0) {
        return "The server address must not have a path after the host";
    }

    int colon = url.indexOf(':');
    if (!_isHost((colon >= 0) ? url.substring(0, colon) : url)) {
        return "The server address needs a valid host, for example http://192.168.1.50:3021";
    }
    if (colon >= 0 && !_isPort(url.substring(colon + 1))) {
        return "The port must be a number from 1 to 65535";
    }

    url = "http://" + url;
    if (url.length() >= outputSize) {
        return "The server address is too long";
    }
    strlcpy(output, url.c_str(), outputSize);
    return NULL;
}

const char* local_panel_check_ssid(const char* ssid) {
    size_t length = strlen(ssid);
    return (length >= 1 && length <= 32) ? NULL : "The network name must have 1 to 32 characters";
}

const char* local_panel_check_wifi_password(const char* password) {
    size_t length = strlen(password);
    bool ok = (length == 0) || (length >= 8 && length <= 63);
    if (length == 64) { // The key itself instead of a password
        ok = true;
        for (size_t i = 0; i < length; i++) {
            ok = ok && isxdigit((unsigned char)password[i]);
        }
    }
    return ok ? NULL : "The WiFi password must have 8 to 63 characters";
}

const char* local_panel_check_setup_password(const char* password) {
    size_t length = strlen(password);
    if (length < 8 || length > 63) {
        return "The setup password must have 8 to 63 characters";
    }
    if (!_isPrintable(password)) { // Phones and browsers encode others differently
        return "The setup password can only have English letters, digits, spaces and common symbols";
    }
    return NULL;
}

const char* local_panel_check_serial(const char* serial) {
    const size_t length = strlen(serial);
    bool ok = length >= 1 && length <= 32;
    for (size_t i = 0; i < length; i++) {
        ok = ok && (isalnum((unsigned char)serial[i]) || serial[i] == '-' || serial[i] == '_');
    }
    return ok ? NULL : "The serial number must have 1 to 32 letters, digits or hyphens";
}

const char* local_panel_check_key(const char* key) {
    const size_t length = strlen(key);
    return (length >= 8 && length <= 64 && _isPrintable(key)) ? NULL 
        : "The key must have 8 to 64 English letters, digits or common symbols";
}

const char* local_panel_check_timezone(const char* rule) {
    for (int i = 0; i < LOCAL_PANEL_NUM_TIMEZONES; i++) {
        if (strcmp(rule, LOCAL_PANEL_TIMEZONES[i].rule) == 0) {
            return NULL;
        }
    }
    return "Please choose a time zone from the list";
}

//==============================================================================
//  Private Function Implementation
//==============================================================================

static uint32_t _recordCrc(const _record_t& record) {
    return crc32(&record, offsetof(_record_t, crc));
}

static uint32_t _dataCrc(const _data_record_t& record) {
    return crc32(&record, offsetof(_data_record_t, crc));
}

//! Settings from before serial number, key and time zone were added
static bool _loadVersion1(local_panel_settings_t* settings) {
    std::unique_ptr<_record_v1_t> record(new _record_v1_t);
    EEPROM.begin(EEPROM_SIZE);
    memcpy(record.get(), EEPROM.getConstDataPtr(), sizeof(_record_v1_t));
    EEPROM.end();
    if (record->magic != SETTINGS_MAGIC || record->version != 1 
            || record->crc != crc32(record.get(), offsetof(_record_v1_t, crc))) {
        return false;
    }
    strlcpy(settings->ssid, record->ssid, sizeof(settings->ssid));
    strlcpy(settings->wifiPassword, record->wifiPassword, sizeof(settings->wifiPassword));
    strlcpy(settings->setupPassword, record->setupPassword, sizeof(settings->setupPassword));
    strlcpy(settings->serverUrl, record->serverUrl, sizeof(settings->serverUrl));
    settings->serverEnabled = record->serverEnabled;
    return true;
}

static bool _isPrintable(const char* text) {
    for (; *text != '\0'; text++) {
        if (*text < ' ' || *text > '~') {
            return false;
        }
    }
    return true;
}

static void _loadChipNetwork(local_panel_settings_t* settings) {
    struct station_config config;
    if (!wifi_station_get_config_default(&config) || config.ssid[0] == 0xFF) { // 0xFF is erased flash
        return;
    }
    // The chip leaves out the end of the text if the full length is used
    memcpy(settings->ssid, config.ssid, sizeof(config.ssid));
    settings->ssid[sizeof(config.ssid)] = '\0';
    memcpy(settings->wifiPassword, config.password, sizeof(config.password));
    settings->wifiPassword[sizeof(config.password)] = '\0';
}

//! Letters, digits, dots and hyphens. No empty parts, and no part starts or ends with a hyphen
static bool _isHost(const String& host) {
    char previous = '.';
    for (char c : host) {
        bool alphanumeric = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!alphanumeric && !(c == '-' && previous != '.') && !(c == '.' && previous != '.' && previous != '-')) {
            return false;
        }
        previous = c;
    }
    return previous != '.' && previous != '-';
}

static bool _isPort(const String& port) {
    if (port.length() < 1 || port.length() > 5) {
        return false;
    }
    for (char c : port) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    return port.toInt() >= 1 && port.toInt() <= MAX_PORT;
}
