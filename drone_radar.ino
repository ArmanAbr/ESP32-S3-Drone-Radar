#include <WiFi.h>
#include <NimBLEDevice.h>

#define BLE_SCAN_TIME 4
#define WIFI_SCAN_INTERVAL 10000
#define BLE_SCAN_INTERVAL 7000

NimBLEScan* pBLEScan;

// =========================
// Utility
// =========================
String escapeJSON(String s) {
  s.replace("\\", "\\\\");
  s.replace("\"", "\\\"");
  s.replace("\n", "\\n");
  s.replace("\r", "");
  return s;
}

String bytesToHex(const uint8_t* data, size_t len) {
  String out = "";
  for (size_t i = 0; i < len; i++) {
    if (data[i] < 0x10) out += "0";
    out += String(data[i], HEX);
    if (i < len - 1) out += " ";
  }
  out.toUpperCase();
  return out;
}

String guessVendor(String name, String raw) {
  String n = name;
  n.toUpperCase();
  raw.toUpperCase();

  if (n.indexOf("DJI") >= 0) return "DJI";
  if (n.indexOf("MAVIC") >= 0) return "DJI";
  if (n.indexOf("PHANTOM") >= 0) return "DJI";
  if (n.indexOf("FPV") >= 0) return "FPV";
  if (n.indexOf("UAS") >= 0) return "UAS";
  if (n.indexOf("RID") >= 0) return "Remote ID";
  if (n.indexOf("DRONE") >= 0) return "Generic Drone";
  if (n.indexOf("OPEN") >= 0) return "OpenDroneID";

  if (raw.indexOf("4F 70 65 6E 44 72 6F 6E 65 49 44") >= 0) return "OpenDroneID";

  return "Unknown";
}

bool looksLikeRemoteID(String name, String rawHex) {
  String n = name;
  String r = rawHex;

  n.toUpperCase();
  r.toUpperCase();

  if (n.indexOf("RID") >= 0) return true;
  if (n.indexOf("DRONE") >= 0) return true;
  if (n.indexOf("UAS") >= 0) return true;
  if (n.indexOf("DJI") >= 0) return true;
  if (n.indexOf("OPENDRONEID") >= 0) return true;

  if (r.indexOf("4F 70 65 6E 44 72 6F 6E 65 49 44") >= 0) return true;

  return false;
}

String guessStatus(bool rid, String vendor) {
  if (rid) return "Likely Remote ID Broadcast";
  if (vendor != "Unknown") return "Possible Drone Device";
  return "Unclassified RF Device";
}

void printJSONEvent(String id, String type, String name, int rssi, String vendor, bool rid, String rawHex, String decodedInfo) {
  String json = "{";
  json += "\"id\":\"" + escapeJSON(id) + "\",";
  json += "\"type\":\"" + escapeJSON(type) + "\",";
  json += "\"name\":\"" + escapeJSON(name) + "\",";
  json += "\"rssi\":" + String(rssi) + ",";
  json += "\"vendor\":\"" + escapeJSON(vendor) + "\",";
  json += "\"remote_id_candidate\":" + String(rid ? "true" : "false") + ",";
  json += "\"status\":\"" + escapeJSON(guessStatus(rid, vendor)) + "\",";
  json += "\"raw_hex\":\"" + escapeJSON(rawHex) + "\",";
  json += "\"decoded_info\":\"" + escapeJSON(decodedInfo) + "\",";
  json += "\"timestamp_ms\":" + String(millis());
  json += "}";
  Serial.println(json);
}

// =========================
// BLE Scan
// =========================
void scanBLE() {
  Serial.println("[BLE] scan_start");

  NimBLEScanResults results = pBLEScan->getResults(BLE_SCAN_TIME * 1000, false);
  int count = results.getCount();

  Serial.print("[BLE] found: ");
  Serial.println(count);

  for (int i = 0; i < count; i++) {
    const NimBLEAdvertisedDevice* device = results.getDevice(i);

    String name = device->getName().c_str();
    if (name == "") name = "(no name)";

    String mac = device->getAddress().toString().c_str();
    int rssi = device->getRSSI();

    String raw = "";
    String decodedInfo = "";

    if (device->haveManufacturerData()) {
      std::string mfg = device->getManufacturerData();
      raw += "MFG: " + bytesToHex((const uint8_t*)mfg.data(), mfg.size()) + " | ";
      decodedInfo += "ManufacturerDataLen=" + String(mfg.size()) + "; ";
    }

    if (device->haveServiceData()) {
      std::string svc = device->getServiceData();
      raw += "SVC: " + bytesToHex((const uint8_t*)svc.data(), svc.size()) + " | ";
      decodedInfo += "ServiceDataLen=" + String(svc.size()) + "; ";
    }

    if (device->haveServiceUUID()) {
      decodedInfo += "UUID=" + String(device->getServiceUUID().toString().c_str()) + "; ";
    }

    bool rid = looksLikeRemoteID(name, raw);
    String vendor = guessVendor(name, raw);

    Serial.print("[BLE] Device: ");
    Serial.print(name);
    Serial.print(" | ");
    Serial.print(mac);
    Serial.print(" | RSSI=");
    Serial.println(rssi);

    printJSONEvent(mac, "BLE", name, rssi, vendor, rid, raw, decodedInfo);
  }

  pBLEScan->clearResults();
  Serial.println("[BLE] scan_end");
}

// =========================
// Wi-Fi Scan
// =========================
void scanWiFi() {
  Serial.println("[WiFi] scan_start");

  int n = WiFi.scanNetworks(false, true);

  Serial.print("[WiFi] found: ");
  Serial.println(n);

  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    String bssid = WiFi.BSSIDstr(i);
    int rssi = WiFi.RSSI(i);
    int ch = WiFi.channel(i);

    String name = ssid.length() ? ssid : "(hidden)";
    String raw = "CH=" + String(ch);
    String decodedInfo = "WiFi Beacon/SSID candidate";

    bool rid = false;
    String upper = name;
    upper.toUpperCase();

    if (upper.indexOf("DJI") >= 0 ||
        upper.indexOf("DRONE") >= 0 ||
        upper.indexOf("RID") >= 0 ||
        upper.indexOf("UAS") >= 0 ||
        upper.indexOf("OPENDRONEID") >= 0) {
      rid = true;
    }

    String vendor = guessVendor(name, raw);

    Serial.print("[WiFi] Device: ");
    Serial.print(name);
    Serial.print(" | ");
    Serial.print(bssid);
    Serial.print(" | RSSI=");
    Serial.println(rssi);

    printJSONEvent(bssid, "WiFi", name, rssi, vendor, rid, raw, decodedInfo);
  }

  WiFi.scanDelete();
  Serial.println("[WiFi] scan_end");
}

// =========================
// Setup / Loop
// =========================
unsigned long lastBLEScan = 0;
unsigned long lastWiFiScan = 0;

void setup() {
  Serial.begin(115200);
  delay(3000);

  Serial.println("=======================");
  Serial.println(" ESP32-S3 DRONE RADAR ");
  Serial.println("=======================");

  WiFi.mode(WIFI_STA);

  NimBLEDevice::init("ESP32-S3 Drone Radar");
  pBLEScan = NimBLEDevice::getScan();
  pBLEScan->setActiveScan(true);
  pBLEScan->setInterval(45);
  pBLEScan->setWindow(15);

  Serial.println("[OK] BLE + WiFi scanner ready.");
}

void loop() {
  if (millis() - lastBLEScan > BLE_SCAN_INTERVAL) {
    scanBLE();
    lastBLEScan = millis();
  }

  if (millis() - lastWiFiScan > WIFI_SCAN_INTERVAL) {
    scanWiFi();
    lastWiFiScan = millis();
  }
}
