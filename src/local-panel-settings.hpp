/**
 * @file local-panel-settings.hpp
 * @author Curt Henrichs
 * @brief Checks and stores the settings of LocalPanel
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Settings are kept in the EEPROM area of the flash, which this library uses alone.
 * Passwords are not encrypted there.
 */

#ifndef LOCAL_PANEL_SETTINGS_HPP
#define LOCAL_PANEL_SETTINGS_HPP

//==============================================================================
//  Libraries
//==============================================================================

#include <stddef.h>

//==============================================================================
//  Preprocessor Constants
//==============================================================================

//! Password of the setup network and settings page until the owner changes it
#ifndef LOCAL_PANEL_DEFAULT_SETUP_PASSWORD
#define LOCAL_PANEL_DEFAULT_SETUP_PASSWORD           "purple-octopus-42"
#endif

//! Time zone until the owner or the sketch sets another one, must be in the list
#ifndef LOCAL_PANEL_DEFAULT_TIMEZONE
#define LOCAL_PANEL_DEFAULT_TIMEZONE                 "PST8PDT,M3.2.0,M11.1.0"
#endif

//! Space for the sketch's own values
#define LOCAL_PANEL_DATA_SIZE                        (64)

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

/**
 * Everything the owner can set. The defaults are used on a new device.
 */
typedef struct _local_panel_settings {
    char ssid[33] = "";             //! WiFi network, empty if none is saved
    char wifiPassword[65] = "";     //! Empty for an open network
    char setupPassword[64] = LOCAL_PANEL_DEFAULT_SETUP_PASSWORD;
    char serverUrl[129] = "";       //! Empty for the default of the sketch
    bool serverEnabled = true;
    char serial[33] = "";           //! Serial number for the server, empty for the default of the sketch
    char key[65] = "";              //! Key for the server, empty for the default of the sketch
    char timezone[49] = "";         //! From the list of time zones, empty for the default of the sketch
} local_panel_settings_t;

/**
 * Entry in the list of time zones
 */
typedef struct _local_panel_timezone {
    const char* name;               //! For the owner
    const char* rule;               //! As POSIX TZ, contains the rules for daylight saving
} local_panel_timezone_t;

extern const local_panel_timezone_t LOCAL_PANEL_TIMEZONES[];
extern const int LOCAL_PANEL_NUM_TIMEZONES;

//==============================================================================
//  Public Function Prototypes
//==============================================================================

/**
 * @brief Reads the saved settings
 * 
 * @param settings is filled with the saved settings. If there are none, or they are damaged, with
 *  the defaults and the network that the chip itself remembers (saved by WiFiManager)
 * @return true if saved settings were found
 */
bool local_panel_settings_load(local_panel_settings_t* settings);
/**
 * @brief Saves the settings. Only writes to the flash if something changed
 * 
 * @return false if writing failed
 */
bool local_panel_settings_save(const local_panel_settings_t* settings);
/**
 * @brief Deletes the settings and the network that the chip itself remembers. Disconnects from WiFi
 *  and can take a moment. Restart afterwards
 */
void local_panel_settings_erase();

/**
 * @brief Keeps up to LOCAL_PANEL_DATA_SIZE bytes for the sketch. Only writes to the flash if something changed
 * 
 * @return false if it is too long or writing failed
 */
bool local_panel_data_save(const void* data, size_t size);
/**
 * @brief Reads what local_panel_data_save kept
 * 
 * @return false if nothing is saved, it is damaged or has another size. The data is unchanged then
 */
bool local_panel_data_load(void* data, size_t size);

/**
 * @brief Checks and tidies up a server address
 * 
 * @param input as typed, "http://" may be missing
 * @param output is set to "http://host" or "http://host:port", unchanged on an error
 * @param outputSize of output
 * @return NULL if fine, otherwise a message for the owner
 */
const char* local_panel_check_url(const char* input, char* output, size_t outputSize);
/**
 * The other checks also return NULL if fine, otherwise a message for the owner
 */
const char* local_panel_check_ssid(const char* ssid);
const char* local_panel_check_wifi_password(const char* password);
const char* local_panel_check_setup_password(const char* password);
const char* local_panel_check_serial(const char* serial);
const char* local_panel_check_key(const char* key);
const char* local_panel_check_timezone(const char* rule);

//==============================================================================

#endif /*LOCAL_PANEL_SETTINGS_HPP*/
