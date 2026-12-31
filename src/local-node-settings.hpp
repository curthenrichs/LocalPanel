/**
 * @file local-node-settings.hpp
 * @author Curt Henrichs
 * @brief Checks and stores the settings of a local node
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Settings are kept in the EEPROM area of the flash, which this library uses alone.
 * Passwords are not encrypted there.
 */

#ifndef LOCAL_NODE_SETTINGS_HPP
#define LOCAL_NODE_SETTINGS_HPP

//==============================================================================
//  Libraries
//==============================================================================

#include <stddef.h>

//==============================================================================
//  Preprocessor Constants
//==============================================================================

//! Password of the setup network and settings page until the owner changes it
#ifndef LOCAL_NODE_DEFAULT_SETUP_PASSWORD
#define LOCAL_NODE_DEFAULT_SETUP_PASSWORD           "purple-octopus-42"
#endif

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

/**
 * Everything the owner can set. The defaults are used on a new device.
 */
typedef struct _local_node_settings {
    char ssid[33] = "";             //! WiFi network, empty if none is saved
    char wifiPassword[65] = "";     //! Empty for an open network
    char setupPassword[64] = LOCAL_NODE_DEFAULT_SETUP_PASSWORD;
    char serverUrl[129] = "";       //! Empty for the default of the sketch
    bool serverEnabled = true;
} local_node_settings_t;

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
bool local_node_settings_load(local_node_settings_t* settings);
/**
 * @brief Saves the settings. Only writes to the flash if something changed
 * 
 * @return false if writing failed
 */
bool local_node_settings_save(const local_node_settings_t* settings);
/**
 * @brief Deletes the settings and the network that the chip itself remembers. Disconnects from WiFi
 *  and can take a moment. Restart afterwards
 */
void local_node_settings_erase();

/**
 * @brief Checks and tidies up a server address
 * 
 * @param input as typed, "http://" may be missing
 * @param output is set to "http://host" or "http://host:port", unchanged on an error
 * @param outputSize of output
 * @return NULL if fine, otherwise a message for the owner
 */
const char* local_node_check_url(const char* input, char* output, size_t outputSize);
/**
 * The other checks also return NULL if fine, otherwise a message for the owner
 */
const char* local_node_check_ssid(const char* ssid);
const char* local_node_check_wifi_password(const char* password);
const char* local_node_check_setup_password(const char* password);

//==============================================================================

#endif /*LOCAL_NODE_SETTINGS_HPP*/
