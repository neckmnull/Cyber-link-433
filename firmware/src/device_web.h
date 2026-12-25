#pragma once

#include <string>

#include "esp_err.h"
#include "json_escape.h"

// On-demand local Russian smartphone companion HTTP UI for Cyber-Link 433 (http://192.168.4.1/).
// Off by default for RF stealth; started only when the operator enables Wi-Fi Web Chat via EC11 or CLI.
namespace device_web {

struct Callbacks { // all of them are set
    // `authorized` is false for a client that has not entered the PIN: no texts, no keys.
    std::string (*get_state_json)(bool authorized) = nullptr;
    bool (*on_sos)(bool active, const std::string& msg, std::string& reply_out) = nullptr;
    bool (*on_send)(const std::string& text, std::string& reply_out) = nullptr;
    bool (*on_pair)(bool via_radio_pod, std::string& reply_out) = nullptr;
    bool (*on_sas)(bool confirm, std::string& reply_out) = nullptr;
    bool (*on_pin)(const std::string& pin, std::string& reply_out) = nullptr;
    bool (*on_provision)(const std::string& pin1, const std::string& pin2, std::string& reply_out) = nullptr;
    bool (*on_range)(bool far, std::string& reply_out) = nullptr;
    bool (*on_relay)(bool on, std::string& reply_out) = nullptr;
    bool (*on_hops)(unsigned limit, std::string& reply_out) = nullptr;
    // Empty `pass` keeps the current one; `idle_min` 0 = never switch off by itself.
    bool (*on_wifi)(const std::string& ssid, const std::string& pass, unsigned idle_min, std::string& reply_out) = nullptr;
    bool (*on_wifi_off)(std::string& reply_out) = nullptr;
    bool (*on_resume)(std::string& reply_out) = nullptr;
    bool (*on_stealth)(bool silent, std::string& reply_out) = nullptr;
    bool (*on_haptic_test)(std::string& reply_out) = nullptr;
    // Entries of the talk before this number, from the microSD card, as JSON.
    bool (*on_history)(unsigned before, std::string& reply_out) = nullptr;
    // create (name, me), invite (name), accept, decline, remove (number), leave, send (text)
    bool (*on_group)(const std::string& what, const std::string& name, const std::string& me, std::string& reply_out) = nullptr;
    bool (*on_key_days)(unsigned days, std::string& reply_out) = nullptr;
    // Empty: the usual mode.
    bool (*on_callsign)(const std::string& sign, std::string& reply_out) = nullptr;
    // Shown to the friend and to whoever looks for this radio; empty: nobody can find it.
    bool (*on_nick)(const std::string& nick, std::string& reply_out) = nullptr;
    // find (number), stop; call: be friends with the found one; accept, decline: the answer to such a call
    bool (*on_find)(const std::string& what, const std::string& number, std::string& reply_out) = nullptr;
    // The clock of the phone that has entered the PIN, minutes from 1970.
    void (*on_clock)(unsigned minutes) = nullptr;
    bool (*on_lock)(std::string& reply_out) = nullptr;
    bool (*on_zeroize)(std::string& reply_out) = nullptr;
};

esp_err_t start_server(const Callbacks& callbacks);
void stop_server();
// Stops handing out the app. False while that is going on: a phone that has gone away holds it for some seconds.
bool app_finished();

// The request that is being answered has brought the right PIN.
void open_session();
// Forgets the browser or app that entered the PIN; it has to enter it again.
void end_session();

// Time of the last request from that client, in ms since boot; 0 before the first one.
uint32_t last_request_ms();
// Looks for the Android app on the card, after the card has been mounted.
void find_app();
uint32_t app_size(); // 0: there is none, or it does not belong to this firmware

} // namespace device_web
