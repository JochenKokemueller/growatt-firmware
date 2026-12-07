#include "AdapterDiagnostics.h"
/*

Add ESP8266 compiler to arduino IDE
  - In your Arduino IDE, go to File -> Preferences
  - Enter http://arduino.esp8266.com/stable/package_esp8266com_index.json into the "Additional Boards Manager URLs"

Used Libs
  - WiFiManager         by tzapu                  https://github.com/tzapu/WiFiManager
  - PubSubClient        by Nick O´Leary           https://github.com/knolleary/pubsubclient
  - DoubleResetDetector by Khai Hoang             https://github.com/khoih-prog/ESP_DoubleResetDetector
  - ModbusMaster        by Doc Walker             https://github.com/4-20ma/ModbusMaster
  - ArduinoJson         by Benoit Blanchon        https://github.com/bblanchon/ArduinoJson
  - Preferences         by vshymanskyy            https://github.com/vshymanskyy/Preferences
  - TeeLog              by Dirk-Willem van Gulik  https://github.com/dirkx/tee-log.git

To install the used libraries, use the embedded library manager (Sketch -> Include Library -> Manage Libraries),
or download them from github (Sketch -> Include Library -> Add .ZIP Library)

Thanks to Jethro Kairys
https://github.com/jkairys/growatt-esp8266

File -> "Show verbose output during:" "compilation".
This will show the path to the binary during compilation
e.g. C:\Users\<username>\AppData\Local\Temp\arduino_build_533155
*/

#include "Config.h"
#ifndef _SHINE_CONFIG_H_
#error Please rename Config.h.example to Config.h
#endif

#include "ShineWifi.h"
#include <TLog.h>
#include "Index.h"
#include "Growatt.h"
#include "ModbusWriteRequest.h"
#include "AdminAccess.h"
#include "AdminWrite.h"
#include "ModbusReadReply.h"
#include "AdminPage.h"
#include "SecurePortal.h"
#include "PortalReconnect.h"
#include <Preferences.h>
#include <WiFiManager.h>

#include "AdminUpload.h"

#if PINGER_SUPPORTED == 1
    #include <Pinger.h>
    #include <PingerResponse.h>
#endif

#if ENABLE_DOUBLE_RESET == 1
    #define ESP_DRD_USE_LITTLEFS    true
    #define ESP_DRD_USE_EEPROM      false
    #define DRD_TIMEOUT             10
    #define DRD_ADDRESS             0
    #include <ESP_DoubleResetDetector.h>
    DoubleResetDetector* drd;
#endif

#if MQTT_SUPPORTED == 1
    #include "ShineMqtt.h"
#endif

#if MQTT_SUPPORTED == 1
    #ifdef MQTTS_ENABLED
        WiFiClientSecure espClient;
    #else
        WiFiClient espClient;
    #endif
    ShineMqtt shineMqtt(espClient);
#endif

Preferences prefs;
Growatt Inverter;
AdminAccess adminAccess;
bool StartedConfigAfterBoot = false;

#if ENABLE_AP_BUTTON == 1 && defined(AP_BUTTON_PRESSED)
byte btnPressed = 0;
#endif

#define NUM_OF_RETRIES 5
char u8RetryCounter = NUM_OF_RETRIES;

uint16_t u16PacketCnt = 0;
#if PINGER_SUPPORTED == 1
    Pinger pinger;
#endif

#ifdef ESP8266
    ESP8266WebServer httpServer(80);
#elif defined(ESP32)
    WebServer httpServer(80);
#endif

#if UPDATE_SUPPORTED == 1
AdminUpload adminUpload;
#endif

WiFiManager wm;
SecurePortal securePortal;
#if MQTT_SUPPORTED == 1
    WiFiManagerParameter* custom_mqtt_server = NULL;
    WiFiManagerParameter* custom_mqtt_port = NULL;
    WiFiManagerParameter* custom_mqtt_topic = NULL;
    WiFiManagerParameter* custom_mqtt_user = NULL;
    WiFiManagerParameter* custom_mqtt_pwd = NULL;

    const static char* serverfile = "/mqtts";
    const static char* portfile = "/mqttp";
    const static char* topicfile = "/mqttt";
    const static char* userfile = "/mqttu";
    const static char* secretfile = "/mqttw";
#endif

#define CONFIG_PORTAL_MAX_TIME_SECONDS 300

char JSONChars[MQTT_MAX_PACKET_SIZE] = "{\"InverterStatus\": -1 }";

// -------------------------------------------------------
// Check the WiFi status and reconnect if necessary
// -------------------------------------------------------
void WiFi_Reconnect()
{
    if (WiFi.status() != WL_CONNECTED)
    {
        digitalWrite(LED_GN, 0);

        if (!reconnectWithPortal(httpServer,
            []() { return wm.autoConnect("GrowattConfig", APPassword); },
            []() { ESP.restart(); })) return;

        Log.print(F("local IP:"));
        Log.println(WiFi.localIP());
        Log.print(F("Hostname: "));
        Log.println(HOSTNAME);

        Log.println(F("WiFi reconnected"));

        digitalWrite(LED_RT, 1);
    }
}

// Connection can fail after sunrise. The stick powers up before the inverter.
// So the detection of the inverter will fail. If no inverter is detected, we have to retry later (s. loop() )
// The detection without running inverter will take several seconds, because the ModBus-Lib has a timeout of 2s 
// for each read access (and we do several of them). The WiFi can crash during this function. Perhaps we can fix 
// this by using the callback function of the ModBus-Lib
void InverterReconnect(void)
{
    // Baudrate will be set here, depending on the version of the stick
    Inverter.begin(Serial);

    if (Inverter.GetWiFiStickType() == ShineWiFi_S)
        Log.println(F("ShineWiFi-S (Serial) found"));
    else if (Inverter.GetWiFiStickType() == ShineWiFi_X)
        Log.println(F("ShineWiFi-X (USB) found"));
    else
        Log.println(F("Error: Unknown Shine Stick"));
}

#if MQTT_SUPPORTED == 1
void loadConfig(MqttConfig* config);
void saveConfig(MqttConfig* config);
void saveParamCallback();
void SetupMqttWifiManagerMenu(MqttConfig &mqttConfig);

void loadConfig(MqttConfig* config)
{
    config->mqttserver = prefs.getString(serverfile, "192.0.2.1");
    config->mqttport = prefs.getString(portfile, "1883");
    config->mqtttopic = prefs.getString(topicfile, "energy/solar");
    config->mqttuser = prefs.getString(userfile, "");
    config->mqttpwd = prefs.getString(secretfile, "");
}

void saveConfig(MqttConfig* config)
{
    prefs.putString(serverfile, config->mqttserver);
    prefs.putString(portfile, config->mqttport);
    prefs.putString(topicfile, config->mqtttopic);
    prefs.putString(userfile, config->mqttuser);
    prefs.putString(secretfile, config->mqttpwd);
}

void saveParamCallback()
{
    Log.println(F("[CALLBACK] saveParamCallback fired"));
    MqttConfig config;

    config.mqttserver = custom_mqtt_server->getValue();
    config.mqttport = custom_mqtt_port->getValue();
    config.mqtttopic = custom_mqtt_topic->getValue();
    config.mqttuser = custom_mqtt_user->getValue();
    config.mqttpwd = custom_mqtt_pwd->getValue();

    saveConfig(&config);

    Serial.println(F("[CALLBACK] saveParamCallback complete restarting ESP"));

    ESP.restart();
}
#endif

void setup()
{
    adminAccess.begin();
    adminAccess.attach(httpServer);
    AdapterDiagnostics::begin(httpServer, adminAccess);
#ifdef ENABLE_SERIAL_DEBUG
    Serial.begin(115200);
    Log.disableSerial(false);
#else
    Log.disableSerial(true);
#endif
    MDNS.begin(HOSTNAME);
    Log.println("Setup()");

    #if ENABLE_DOUBLE_RESET == 1
        drd = new DoubleResetDetector(DRD_TIMEOUT, DRD_ADDRESS);
    #endif

    pinMode(LED_GN, OUTPUT);
    pinMode(LED_RT, OUTPUT);
    pinMode(LED_BL, OUTPUT);

    #if MQTT_SUPPORTED == 1
    prefs.begin("ShineWifi");
    #endif

    #if ENABLE_DOUBLE_RESET == 1
    if (drd->detectDoubleReset()) {
    Log.println(F("Double reset detected"));
        StartedConfigAfterBoot = true;
    }
    #endif

    WiFi.hostname(HOSTNAME);
    WiFi.mode(WIFI_STA); // explicitly set mode, esp defaults to STA+AP

    Log.begin();
    #if MQTT_SUPPORTED == 1
        MqttConfig mqttConfig;
        SetupMqttWifiManagerMenu(mqttConfig);
    #endif

#if MQTT_SUPPORTED == 1
    securePortal.install(wm, adminAccess, saveParamCallback);
#else
    securePortal.install(wm, adminAccess);
#endif

    digitalWrite(LED_BL, 1);
    // Set a timeout so the ESP doesn't hang waiting to be configured, for instance after a power failure
    wm.setConfigPortalTimeout(CONFIG_PORTAL_MAX_TIME_SECONDS);
    // Automatically connect using saved credentials,
    // if connection fails, it starts an access point with the specified name ("GrowattConfig")
    bool res = wm.autoConnect("GrowattConfig", APPassword); // password protected wificonfig ap

    if (!res)
    {
        Log.println(F("Failed to connect"));
        ESP.restart();
    }
    else
    {
        digitalWrite(LED_BL, 0);
        //if you get here you have connected to the WiFi
        Log.println(F("WIFI connected...yeey :)"));
    }

    while (WiFi.status() != WL_CONNECTED)
    {
        WiFi_Reconnect();
    }

    #if MQTT_SUPPORTED == 1
        #ifdef MQTTS_ENABLED
            espClient.setCACert(MQTTS_BROKER_CA_CERT);
        #endif
        shineMqtt.mqttSetup(mqttConfig);
    #else
        setupMenu(false);
    #endif

    httpServer.on("/status", SendJsonSite);
    httpServer.on("/uistatus", SendUiJsonSite);
    httpServer.on("/StartAp", HTTP_ANY, StartConfigAccessPoint);
    httpServer.on("/admin", HTTP_ANY, []() { if (adminAccess.require(httpServer, AdminUse::View)) httpServer.send_P(200, "text/html", ADMIN_PAGE); });
    httpServer.on("/admin/token", HTTP_ANY, []() { adminAccess.sendToken(httpServer); });
    httpServer.on("/postQueryModbus", HTTP_POST, handlePostQuery);
    httpServer.on("/", MainPage);
    Inverter.InitProtocol();
    InverterReconnect();
    #if UPDATE_SUPPORTED == 1
        adminUpload.install(httpServer, adminAccess);
    #endif
    httpServer.begin();
}

#if MQTT_SUPPORTED == 1
void SetupMqttWifiManagerMenu(MqttConfig &mqttConfig) {
    loadConfig(&mqttConfig);

    custom_mqtt_server = new WiFiManagerParameter("server", "mqtt server", mqttConfig.mqttserver.c_str(), 40);
    custom_mqtt_port = new WiFiManagerParameter("port", "mqtt port", mqttConfig.mqttport.c_str(), 6);
    custom_mqtt_topic = new WiFiManagerParameter("topic", "mqtt topic", mqttConfig.mqtttopic.c_str(), 64);
    custom_mqtt_user = new WiFiManagerParameter("username", "mqtt username", mqttConfig.mqttuser.c_str(), 40);
    custom_mqtt_pwd = new WiFiManagerParameter("password", "mqtt password", mqttConfig.mqttpwd.c_str(), 64);

    wm.addParameter(custom_mqtt_server);
    wm.addParameter(custom_mqtt_port);
    wm.addParameter(custom_mqtt_topic);
    wm.addParameter(custom_mqtt_user);
    wm.addParameter(custom_mqtt_pwd);
    wm.setSaveParamsCallback(saveParamCallback);

    setupMenu(true);
}
#endif

/**
 * @brief create custom wifimanager menu entries
 * 
 * @param enableCustomParams enable custom params aka. mqtt settings
 */
void setupMenu(bool enableCustomParams){
    std::vector<const char*> menu = { "wifi","wifinoscan"};
    if(enableCustomParams){
        menu.push_back("param");
    }
    menu.push_back("sep");
    menu.push_back("erase");
    menu.push_back("restart");
    
    wm.setMenu(menu); // custom menu, pass vector
}


void SendJsonSite(void)
{
    JSONChars[0] = '\0';
    Inverter.CreateJson(JSONChars, WiFi.macAddress().c_str());
    httpServer.send(200, "application/json", JSONChars);
}

void SendUiJsonSite(void)
{
    JSONChars[0] = '\0';
    Inverter.CreateUIJson(JSONChars);
    httpServer.send(200, "application/json", JSONChars);
}

void StartConfigAccessPoint(void)
{
    if (httpServer.method() != HTTP_POST) { httpServer.send(405, "text/plain", "Method not allowed"); return; }
    if (!adminAccess.require(httpServer, AdminUse::Mutate)) return;
    httpServer.send(200, "text/plain", "Configuration access point requested");
    StartedConfigAfterBoot = true;
}

void MainPage(void)
{
    httpServer.send(200, "text/html", MAIN_page);
}

void handlePostQuery()
{
    AdapterDiagnostics::phase(AdapterDiagnostics::HttpBegin, AdapterDiagnostics::Http);
    char* msg;
    uint16_t u16Tmp;
    uint32_t u32Tmp;

    msg = JSONChars;
    msg[0] = 0;

    const String contentType = httpServer.header("Content-Type");
    const bool plainWrite = contentType.length() == 10 && contentType == "text/plain";
    const String operation = httpServer.arg("operation");
    if (!plainWrite && (!httpServer.hasArg("reg") || !httpServer.hasArg("val") ||
        operation.length() != 1 || operation[0] != 'R'))
    {
        AdapterDiagnostics::phase(AdapterDiagnostics::ResponseBegin, AdapterDiagnostics::Http);
        httpServer.send(400, "text/plain", "400: Invalid Request");
        AdapterDiagnostics::phase(AdapterDiagnostics::ResponseEnd, AdapterDiagnostics::Http);
        return;
    }
    else
    {
        if (!plainWrite)
        {
            if (httpServer.arg("registerType") == "I")
            {
                if (httpServer.arg("type") == "16b")
                {
                    if (Inverter.ReadInputReg(httpServer.arg("reg").toInt(), &u16Tmp))
                    {
                        formatModbus16(msg, sizeof(JSONChars), u16Tmp);
                    }
                    else
                    {
                        sprintf(msg, "Read 16b Input register %ld impossible - not connected?", httpServer.arg("reg").toInt());
                    }
                }
                else
                {
                    if (Inverter.ReadInputReg(httpServer.arg("reg").toInt(), &u32Tmp))
                    {
                        sprintf(msg, "%d", u32Tmp);
                    }
                    else
                    {
                        sprintf(msg, "Read 32b Input register %ld impossible - not connected?", httpServer.arg("reg").toInt());
                    }
                }
            }
            else
            {
                if (httpServer.arg("type") == "16b")
                {
                    if (Inverter.ReadHoldingReg(httpServer.arg("reg").toInt(), &u16Tmp))
                    {
                        formatModbus16(msg, sizeof(JSONChars), u16Tmp);
                    }
                    else
                    {
                        sprintf(msg, "Read 16b Holding register %ld impossible - not connected?", httpServer.arg("reg").toInt());
                    }
                }
                else
                {
                    if (Inverter.ReadHoldingReg(httpServer.arg("reg").toInt(), &u32Tmp))
                    {
                        sprintf(msg, "%d", u32Tmp);
                    }
                    else
                    {
                        sprintf(msg, "Read 32b Holding register %ld impossible - not connected?", httpServer.arg("reg").toInt());
                    }
                }
            }
        }
        else
        {
            const String body = httpServer.arg("plain");
            const String contentLength = httpServer.header("Content-Length");
#if defined(ESP8266)
            const bool queryArguments = httpServer.args() != 0;
#else
            const bool queryArguments = httpServer.args() != 1 ||
                httpServer.argName(0).length() != 5 || httpServer.argName(0) != "plain";
#endif
            const ModbusWriteBody input{body.c_str(), body.length(),
                contentType.c_str(), contentType.length(), contentLength.c_str(),
                contentLength.length(), queryArguments};
            const auto outcome = dispatchAdminWrite(Inverter, input, []() { return adminAccess.require(httpServer, AdminUse::Mutate); }, GROWATT_CHARGE_WRITES_ONLY == 1);
            if (outcome.status == AdminWriteStatus::GuardDenied) return;
            if (outcome.status != AdminWriteStatus::Executed) {
                httpServer.send(outcome.status == AdminWriteStatus::DeniedRegister ? 403 : 400, "text/plain", "Invalid or forbidden write request"); return;
            }
            const auto& request = outcome.request;
            const uint8_t modbusResult = outcome.modbusResult;
            if (modbusResult == 0x00)
            {
                if (request.function == 16)
                    sprintf(msg, "Wrote 2 Holding Registers starting at %u to values %u, %u!",
                        static_cast<unsigned>(request.address), static_cast<unsigned>(request.values[0]),
                        static_cast<unsigned>(request.values[1]));
                else
                    sprintf(msg, "Wrote Holding Register %u to a value of %u!",
                        static_cast<unsigned>(request.address), static_cast<unsigned>(request.values[0]));
            }
            else if (request.function == 16)
            {
                sprintf(msg, "Write Holding register pair %u/%u failed (Modbus error 0x%02X)",
                    static_cast<unsigned>(request.address), static_cast<unsigned>(request.address + 1),
                    static_cast<unsigned>(modbusResult));
            }
            else
            {
                sprintf(msg, "Write 16b Holding register %u failed (Modbus error 0x%02X)",
                    static_cast<unsigned>(request.address), static_cast<unsigned>(modbusResult));
            }
        }
        AdapterDiagnostics::phase(AdapterDiagnostics::ResponseBegin, AdapterDiagnostics::Http);
        httpServer.send(200, "text/plain", msg);
        AdapterDiagnostics::phase(AdapterDiagnostics::ResponseEnd, AdapterDiagnostics::Http);
        return;
    }
}





// -------------------------------------------------------
// Main loop
// -------------------------------------------------------
long ButtonTimer = 0;
long LEDTimer = 0;
long RefreshTimer = 0;
long WifiRetryTimer = 0;

void loop()
{
    adminAccess.tick();
    AdapterDiagnostics::loopTick();
    #if ENABLE_DOUBLE_RESET
        drd->loop();
    #endif

    Log.loop();
    long now = millis();
    char readoutSucceeded;

#if ENABLE_AP_BUTTON == 1 && defined(AP_BUTTON_PRESSED)
    if ((now - ButtonTimer) > BUTTON_TIMER)
    {
        ButtonTimer = now;

        if( AP_BUTTON_PRESSED )
        {
            if (btnPressed > 5)
            {
                Log.println(F("Handle press"));
                StartedConfigAfterBoot = true;
            }
            else
            {
                btnPressed++;
            }
            Log.print(F("Btn pressed"));
        }
        else
        {
            btnPressed = 0;
        }
    }
#endif

    if (StartedConfigAfterBoot == true)
    {
        digitalWrite(LED_BL, 1);
        httpServer.stop();
        Log.println(F("Config after boot started"));
        wm.setConfigPortalTimeout(CONFIG_PORTAL_MAX_TIME_SECONDS);
        wm.startConfigPortal("GrowattConfig", APPassword);
        digitalWrite(LED_BL, 0);
        delay(3000);
        ESP.restart();
    }

    WiFi_Reconnect();

    #if MQTT_SUPPORTED == 1
        if (shineMqtt.mqttReconnect())
        {
            shineMqtt.loop();
        }
    #endif

    httpServer.handleClient();
#if UPDATE_SUPPORTED == 1
    adminUpload.poll();
#endif

    // Toggle green LED with 1 Hz (alive)
    // ------------------------------------------------------------
    if ((now - LEDTimer) > LED_TIMER)
    {
        if (WiFi.status() == WL_CONNECTED)
            digitalWrite(LED_GN, !digitalRead(LED_GN));
        else
            digitalWrite(LED_GN, 0);

        LEDTimer = now;
    }

    // InverterReconnect() takes a long time --> wifi will crash
    // Do it only every two minutes
    if ((now - WifiRetryTimer) > WIFI_RETRY_TIMER)
    {
        if (Inverter.GetWiFiStickType() == Undef_stick)
            InverterReconnect();
        WifiRetryTimer = now;
    }

    // Read Inverter every REFRESH_TIMER ms [defined in config.h]
    // ------------------------------------------------------------
    if ((now - RefreshTimer) > REFRESH_TIMER)
    {
        if ((WiFi.status() == WL_CONNECTED) && (Inverter.GetWiFiStickType()))
        {
            AdapterDiagnostics::phase(AdapterDiagnostics::PollBegin, AdapterDiagnostics::Background);
            readoutSucceeded = 0;
            while ((u8RetryCounter) && !(readoutSucceeded))
            {
                #if SIMULATE_INVERTER == 1
                if (1) // do it always
                #else
                if (Inverter.ReadData()) // get new data from inverter
                #endif
                {
                    Log.println(F("ReadData() successful"));
                    u16PacketCnt++;
                    u8RetryCounter = NUM_OF_RETRIES;

                    // Create JSON string
                    JSONChars[0] = '\0';
                    Inverter.CreateJson(JSONChars, WiFi.macAddress().c_str());

                    #if MQTT_SUPPORTED == 1
                    shineMqtt.mqttPublish(JSONChars);
                    #endif

                    digitalWrite(LED_RT, 0); // clear red led if everything is ok
                    // leave while-loop
                    readoutSucceeded = 1;
                }
                else
                {
                    Log.println(F("ReadData() NOT successful"));
                    if (u8RetryCounter)
                    {
                        u8RetryCounter--;
                    }
                    else
                    {
                        Log.println(F("Retry counter"));
                        sprintf(JSONChars, "{\"InverterStatus\": -1 }");
                        #if MQTT_SUPPORTED == 1
                            shineMqtt.mqttPublish(JSONChars);
                        #endif
                        digitalWrite(LED_RT, 1); // set red led in case of error
                    }
                }
            }
            u8RetryCounter = NUM_OF_RETRIES;
            AdapterDiagnostics::phase(AdapterDiagnostics::PollEnd, AdapterDiagnostics::Background);
        }

        #if MQTT_SUPPORTED == 1
        shineMqtt.updateMqttLed();
        #endif

        #if PINGER_SUPPORTED == 1
            //frequently check if gateway is reachable
            if (pinger.Ping(GATEWAY_IP) == false)
                WiFi.disconnect();
        #endif

        RefreshTimer = now;
    }
}
