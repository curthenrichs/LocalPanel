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

//==============================================================================

#endif /*LOCAL_NODE_WEB_HPP*/
