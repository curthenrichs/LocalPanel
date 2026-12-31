/**
 * @file local-node-settings.cpp
 * @author Curt Henrichs
 * @brief Checks and stores the settings of a local node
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

extern "C" {
#include <user_interface.h>
}

#include "./local-node-settings.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define SETTINGS_MAGIC                  (0x444E4F4CUL)  // "LOND"
#define SETTINGS_VERSION                (1)             // Raise when local_node_settings_t changes
#define MAX_PORT                        (65535L)
#define ERASE_TIMEOUT                   (2000UL)        // ms

//==============================================================================
//  Data Structure Declaration
//==============================================================================

/**
 * What is in the flash
 */
typedef struct _record {
    uint32_t magic;
    uint32_t version;
    local_node_settings_t settings;
    uint32_t crc;                       //! Over everything before it
} _record_t;

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static uint32_t _recordCrc(const _record_t& record);
static void _loadChipNetwork(local_node_settings_t* settings);
static bool _isHost(const String& host);
static bool _isPort(const String& port);

//==============================================================================
//  Public Function Implementation - Storage
//==============================================================================

bool local_node_settings_load(local_node_settings_t* settings) {
    _record_t record;
    EEPROM.begin(sizeof(record));
    memcpy((void*)&record, EEPROM.getConstDataPtr(), sizeof(record));
    EEPROM.end();

    if (record.magic == SETTINGS_MAGIC && record.version == SETTINGS_VERSION 
            && record.crc == _recordCrc(record)) {
        *settings = record.settings;
        return true;
    }

    *settings = local_node_settings_t();
    _loadChipNetwork(settings);
    return false;
}

bool local_node_settings_save(const local_node_settings_t* settings) {
    // Start with zeros, so that the same settings always give the same bytes
    _record_t record;
    memset((void*)&record, 0, sizeof(record));
    record.magic = SETTINGS_MAGIC;
    record.version = SETTINGS_VERSION;
    strlcpy(record.settings.ssid, settings->ssid, sizeof(record.settings.ssid));
    strlcpy(record.settings.wifiPassword, settings->wifiPassword, sizeof(record.settings.wifiPassword));
    strlcpy(record.settings.setupPassword, settings->setupPassword, sizeof(record.settings.setupPassword));
    strlcpy(record.settings.serverUrl, settings->serverUrl, sizeof(record.settings.serverUrl));
    record.settings.serverEnabled = settings->serverEnabled;
    record.crc = _recordCrc(record);

    EEPROM.begin(sizeof(record));
    const uint8_t* bytes = (const uint8_t*)&record;
    for (size_t i = 0; i < sizeof(record); i++) {
        EEPROM.write(i, bytes[i]); // Only counts as a change if the byte is different
    }
    return EEPROM.end();
}

void local_node_settings_erase() {
    EEPROM.begin(sizeof(_record_t));
    for (size_t i = 0; i < sizeof(_record_t); i++) {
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

//==============================================================================
//  Public Function Implementation - Checks
//==============================================================================

const char* local_node_check_url(const char* input, char* output, size_t outputSize) {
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

const char* local_node_check_ssid(const char* ssid) {
    size_t length = strlen(ssid);
    return (length >= 1 && length <= 32) ? NULL : "The network name must have 1 to 32 characters";
}

const char* local_node_check_wifi_password(const char* password) {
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

const char* local_node_check_setup_password(const char* password) {
    size_t length = strlen(password);
    if (length < 8 || length > 63) {
        return "The setup password must have 8 to 63 characters";
    }
    for (size_t i = 0; i < length; i++) {
        if (password[i] < ' ' || password[i] > '~') { // Phones and browsers encode others differently
            return "The setup password can only have English letters, digits, spaces and common symbols";
        }
    }
    return NULL;
}

//==============================================================================
//  Private Function Implementation
//==============================================================================

static uint32_t _recordCrc(const _record_t& record) {
    return crc32(&record, offsetof(_record_t, crc));
}

static void _loadChipNetwork(local_node_settings_t* settings) {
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
