/**
 * @file local-node-web.hpp
 * @author Curt Henrichs
 * @brief Settings page of a local node
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Used inside the library. On the home network the page needs a login. On the setup network it does
 * not, because joining that already took the setup password.
 */

#ifndef LOCAL_NODE_WEB_HPP
#define LOCAL_NODE_WEB_HPP

//==============================================================================
//  Libraries
//==============================================================================

#include "./local-node.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define LOCAL_NODE_LOGIN_USER           "admin"
#define LOCAL_NODE_SETTINGS_PATH        "/settings"
#define LOCAL_NODE_REQUEST_TIMEOUT      (30000UL)   //! The chip restarts if one request takes longer (ms)

//==============================================================================
//  Public Function Prototypes
//==============================================================================

void local_node_web_begin(local_node_t* node);
/**
 * @brief Answers requests and searches for networks. Call after the WiFi part of an update
 */
void local_node_web_update(local_node_t* node);
/**
 * @brief Makes text from outside, such as network names, safe to show in a page
 */
String local_node_escape_html(const String& text);
/**
 * For pages of the library. The first two answer the request themselves if they return false
 */
bool local_node_web_is_allowed();           //! Asks for the login if needed
bool local_node_web_has_form_code();
String local_node_web_form_code_field();
bool local_node_web_on_setup_network();
void local_node_web_redirect(const String& location);
void local_node_web_open_settings();
String local_node_web_page_start(const String& head); //! Up to the heading, with the name of the device
void local_node_web_send_page(int code, const String& page);

/**
 * @brief True if a request came over the setup network, which needs no login
 * 
 * The address it was sent to is not enough: the chip also answers on the home network for the
 * address of its setup network.
 * @param local address that the request was sent to
 * @param remote address that it came from
 * @param ap address of the setup network, always with mask 255.255.255.0
 * @param station address on the home network, 0.0.0.0 if not connected
 * @param stationMask of the home network
 */
bool local_node_is_setup_client(const IPAddress& local, const IPAddress& remote, const IPAddress& ap, 
        const IPAddress& station, const IPAddress& stationMask);

//==============================================================================

#endif /*LOCAL_NODE_WEB_HPP*/
