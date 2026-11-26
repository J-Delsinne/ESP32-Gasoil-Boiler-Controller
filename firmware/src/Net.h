#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

// Wifi en tijd. De regeling zelf heeft geen netwerk nodig.
//
// Eerste setup (nog geen wifi ingesteld, of de ingestelde wifi heeft nog nooit
// gewerkt): een open hotspot "Mazoutketel-setup" met captive portal, zodat de
// instelpagina vanzelf opent.
//
// Daarna: valt de wifi langer dan een minuut weg, dan komt dezelfde hotspot
// terug als noodingang, maar dan met wachtwoord. Anders kan iedereen in de
// buurt de ketel bedienen telkens de router even uitvalt. Dat wachtwoord is
// instelbaar; zolang er geen eigen wachtwoord is, geldt de standaardwaarde.
class Net {
 public:
  static constexpr const char* kApSsid = "Mazoutketel-setup";
  static constexpr const char* kDefaultApPassword = "mazoutketel";
  static constexpr const char* kHostname = "mazoutketel";

  // Wachtwoord van de nood-hotspot. Leeg of korter dan 8 tekens (de ondergrens van WPA2) = de standaardwaarde.
  void setApPassword(const String& password) {
    String next = password.length() >= 8 ? password : String(kDefaultApPassword);
    if (next == apPass_) return;
    apPass_ = next;
    if (ap_ && !setup_) {  // de noodingang staat open: meteen met het nieuwe wachtwoord
      stopAp();
      startAp();
    }
  }
  const String& apPassword() const { return apPass_; }

  void begin() {
    Preferences p;
    p.begin("net", true);
    ssid_ = p.getString("ssid", "");
    pass_ = p.getString("pass", "");
    proven_ = p.getBool("ok", false);
    p.end();
    setup_ = ssid_.length() == 0 || !proven_;

    WiFi.persistent(false);
    WiFi.setHostname(kHostname);
    WiFi.setAutoReconnect(true);
    if (setup_) {
      startAp();
    } else {
      WiFi.mode(WIFI_STA);
    }
    if (ssid_.length()) WiFi.begin(ssid_.c_str(), pass_.c_str());
    lastUp_ = millis();
    // Belgische tijd met automatische zomertijd.
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");
  }

  void loop() {
    if (dns_) dnsServer_.processNextRequest();
    bool up = WiFi.status() == WL_CONNECTED;
    if (up) {
      lastUp_ = millis();
      if (!mdns_) mdns_ = MDNS.begin(kHostname);
      if (!proven_) {
        proven_ = true;  // deze wifi werkt: de eerste setup is voorbij
        setup_ = false;
        Preferences p;
        p.begin("net", false);
        p.putBool("ok", true);
        p.end();
      }
      if (ap_) stopAp();
    } else if (!ap_ && millis() - lastUp_ > 60000) {
      startAp();  // wifi al een minuut weg: hotspot als noodingang
    }
  }

  void setCredentials(const String& ssid, const String& pass) {
    Preferences p;
    p.begin("net", false);
    p.putString("ssid", ssid);
    p.putString("pass", pass);
    p.putBool("ok", false);
    p.end();
  }

  bool connected() const { return WiFi.status() == WL_CONNECTED; }
  bool apActive() const { return ap_; }
  bool setupMode() const { return setup_; }
  const String& ssid() const { return ssid_; }
  String ip() const { return connected() ? WiFi.localIP().toString() : WiFi.softAPIP().toString(); }
  static bool timeSynced() { return time(nullptr) > 1700000000; }

 private:
  void startAp() {
    WiFi.mode(WIFI_AP_STA);  // AP + station, zodat zoeken naar netwerken blijft werken
    if (setup_) {
      WiFi.softAP(kApSsid);  // open, alleen tijdens de eerste setup
      dnsServer_.setErrorReplyCode(DNSReplyCode::NoError);
      dns_ = dnsServer_.start(53, "*", WiFi.softAPIP());  // elk adres leidt naar de instelpagina
    } else {
      WiFi.softAP(kApSsid, apPass_.c_str());
    }
    ap_ = true;
  }

  void stopAp() {
    if (dns_) {
      dnsServer_.stop();
      dns_ = false;
    }
    WiFi.softAPdisconnect(true);
    ap_ = false;
  }

  DNSServer dnsServer_;
  String ssid_;
  String pass_;
  String apPass_ = kDefaultApPassword;
  bool proven_ = false;
  bool setup_ = false;
  bool ap_ = false;
  bool dns_ = false;
  bool mdns_ = false;
  uint32_t lastUp_ = 0;
};
