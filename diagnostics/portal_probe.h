#pragma once

// Bench-only observer, injected into a private source copy by the builder.
#include <Arduino.h>
#include <ESP8266WebServer.h>
#include "SecurePortal.h"
#include "AdminAccess.h"

class PortalProbe {
public:
    void install(SecurePortal& portal, AdminAccess& access, ESP8266WebServer& application) {
        application.on("/__bench", HTTP_ANY, [this, &application, &access]() {
            if (access.require(application, AdminUse::View)) send(application);
        });
        portal.onServerCreated([this](AdminServer&) { ++portalEntries; });
        portal.onBench([this](AdminServer& server) { send(server); });
    }

    void tick() { ++loopCount; }

    void noteButtonTrigger() {
        ++buttonTriggers;
        // This is a new sample after entering the branch, not its condition sample.
        triggerA0Sample = analogRead(A0);
    }

private:
    uint32_t portalEntries = 0;
    uint32_t loopCount = 0;
    uint32_t buttonTriggers = 0;
    int triggerA0Sample = -1;

    void send(ESP8266WebServer& server) {
        // Sample before allocating the response String. Handler registration and
        // these counters still contribute to the instrumented board's heap use.
        const auto heap = ESP.getFreeHeap();
        const auto block = ESP.getMaxFreeBlockSize();
        char body[360];
        snprintf(body, sizeof(body),
            "{\"bench\":true,\"chip_id\":%lu,\"uptime_ms\":%lu,\"a0\":%d,"
            "\"free_heap\":%lu,\"max_block\":%lu,\"portal_entries\":%lu,"
            "\"loop_count\":%lu,\"button_triggers\":%lu,\"trigger_a0_sample\":%d}",
            static_cast<unsigned long>(ESP.getChipId()), millis(), analogRead(A0),
            static_cast<unsigned long>(heap), static_cast<unsigned long>(block),
            static_cast<unsigned long>(portalEntries), static_cast<unsigned long>(loopCount),
            static_cast<unsigned long>(buttonTriggers), triggerA0Sample);
        server.send(200, "application/json", body);
    }
};
