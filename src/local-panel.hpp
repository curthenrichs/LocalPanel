/**
 * @file local-panel.hpp
 * @author Curt Henrichs
 * @brief LocalPanel - joins WiFi in the background and opens a setup network when needed
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 */

#ifndef LOCAL_PANEL_HPP
#define LOCAL_PANEL_HPP

//==============================================================================
//  Libraries
//==============================================================================

#include <time.h>
#include <ESP8266WebServer.h>

#include "./local-panel-settings.hpp"
#include "./local-panel-logic.hpp"
#include "./local-panel-dashboard.hpp"

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

/**
 * One device. Only one per sketch, because there is only one WiFi
 */
typedef struct _local_panel {

    /**
     * Set these before local_panel_begin
     */
    const char* name = "esp8266";       //! Kind of device, e.g. "grow-light". Letters, digits and hyphens
    const char* defaultServerUrl = "";  //! Used until the owner sets another address
    const char* defaultSerial = "";     //! Serial number and key for the server, until the owner sets others
    const char* defaultKey = "";
    const char* defaultTimezone = LOCAL_PANEL_DEFAULT_TIMEZONE;
    const local_panel_control_t* controls = NULL; //! What can be controlled, must stay in memory
    int numControls = 0;

    /**
     * Called from local_panel_update. Set to NULL if not used
     */
    struct _local_panel_hooks {
        void (*connectedCb)(struct _local_panel* panel) = NULL;       //! Joined the home network
        void (*serverChangedCb)(struct _local_panel* panel) = NULL;   //! Address, on/off, serial number or key changed
    } hooks;

    /**
     * Used by the library
     */
    struct _local_panel_state {
        local_panel_settings_t settings;
        local_panel_logic_t logic;
        char id[33] = "";               //! Name plus end of the chip id
        char newSsid[33] = "";          //! Network from the settings page
        char newPassword[65] = "";
        bool newNetwork = false;        //! Try it soon
        unsigned long newNetworkTime = 0; //! When it was entered (millis)
        bool pageUsed = false;          //! Since the last update
        String newResult;               //! Why the new network did not work
        unsigned long newResultTime = 0; //! When that happened (ms)
        char serverUrl[129] = "";       //! In use, from the settings or the default
        char serial[33] = "";           //! In use, from the settings or the default
        char key[65] = "";
        bool apUp = false;              //! Setup network was opened successfully
        unsigned long apTime = 0;       //! Last attempt to open it (ms)
        String statusText;
    } state;
} local_panel_t;

//==============================================================================
//  Public Function Prototypes
//==============================================================================

/**
 * @brief Loads the settings and starts WiFi. Does not wait for the network
 */
void local_panel_begin(local_panel_t* panel, unsigned long now);
/**
 * @brief Call in every loop(). Does not wait for the network
 */
void local_panel_update(local_panel_t* panel, unsigned long now);

//! True while on the home network
bool local_panel_is_connected(local_panel_t* panel);
//! True if the owner wants the device to use a server
bool local_panel_server_enabled(local_panel_t* panel);
//! Server address, "http://host:port". The pointer stays valid and always shows the address in use
const char* local_panel_server_url(local_panel_t* panel);
//! Serial number and key for the server. The pointers stay valid and always show what is in use
const char* local_panel_serial(local_panel_t* panel);
const char* local_panel_key(local_panel_t* panel);
/**
 * @brief Local time in the owner's time zone. Needs the internet once after each start
 * @return false if the time is not known yet
 */
bool local_panel_local_time(struct tm* local);
//! Name on the network, e.g. "grow-light-a1b2"
const char* local_panel_id(local_panel_t* panel);
//! Deletes all settings and restarts, e.g. for a reset button
void local_panel_reset(local_panel_t* panel);
//! To add pages
ESP8266WebServer* local_panel_web_server(local_panel_t* panel);

/**
 * @brief Saves changed settings. Tells the sketch if the server changed. A change of the network is
 *  only used after a restart, see local_panel_try_network
 * 
 * @param settings replaces everything, so change a fresh copy of panel->state.settings
 * @return false if saving failed, nothing is changed then
 */
bool local_panel_change_settings(local_panel_t* panel, const local_panel_settings_t* settings);
/**
 * @brief Tries another network. It is saved if it works, otherwise the old one is used again
 */
void local_panel_try_network(local_panel_t* panel, const char* ssid, const char* password);
/**
 * @brief Describes the connection for the owner. Contains the network name, so escape it in a page
 * @return text, valid until the next call
 */
const char* local_panel_status_text(local_panel_t* panel);

//==============================================================================

#endif /*LOCAL_PANEL_HPP*/
