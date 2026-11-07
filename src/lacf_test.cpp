#include "lacf_test.h"
#include "utils.h"

#ifdef LACF_RF_TEST
#include <ESPAsyncWebServer.h>
#include <vector>
#include "configuration.h"
#include "lacf_frame.h"
#include "lora_utils.h"

extern Configuration Config;
#endif

namespace LACF_Test {

#ifdef LACF_RF_TEST
    namespace {
        constexpr size_t LOG_BYTES = 12000;
        constexpr size_t LOG_LINES = 128;
        struct Line { uint32_t sequence; String text; };
        Line lines[LOG_LINES];
        size_t lineStart = 0;
        size_t lineCount = 0;
        size_t logBytes = 0;
        uint32_t sequence = 0;
        SemaphoreHandle_t logLock = nullptr;

        volatile bool pending = false;          // set by the web task, cleared by loop()
        String pendingName;
        String pendingTnc2;
        std::vector<uint8_t> pendingRaw;

        bool authorized(AsyncWebServerRequest* request) {
            if (!Config.webadmin.active) return true;
            if (request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str())) return true;
            request->requestAuthentication();
            return false;
        }

        bool fromHex(const String& text, std::vector<uint8_t>& out) {
            if (text.length() == 0 || text.length() % 2 != 0 || text.length() > 2 * LACF::MAX_FRAME) return false;
            out.clear();
            for (size_t i = 0; i < text.length(); i += 2) {
                char a = text[i], b = text[i + 1];
                if (!isxdigit(a) || !isxdigit(b)) return false;
                auto value = [](char c) { return isdigit(c) ? c - '0' : tolower(c) - 'a' + 10; };
                out.push_back(static_cast<uint8_t>(value(a) << 4 | value(b)));
            }
            return true;
        }

        void handleLog(AsyncWebServerRequest* request) {
            if (!authorized(request)) return;
            const uint32_t since = request->hasParam("since") ? request->getParam("since")->value().toInt() : 0;
            String body;
            if (logLock != nullptr) xSemaphoreTake(logLock, portMAX_DELAY);
            for (size_t i = 0; i < lineCount; ++i) {
                const Line& line = lines[(lineStart + i) % LOG_LINES];
                if (line.sequence > since) body += String(line.sequence) + " " + line.text + "\n";
            }
            if (logLock != nullptr) xSemaphoreGive(logLock);
            request->send(200, "text/plain", body);
        }

        void handleTx(AsyncWebServerRequest* request) {
            if (!authorized(request)) return;
            if (pending) { request->send(409, "text/plain", "busy\n"); return; }
            const String name = request->hasParam("name", true) ? request->getParam("name", true)->value() : "";
            std::vector<uint8_t> raw;
            String tnc2;
            if (request->hasParam("hex", true)) {
                if (!fromHex(request->getParam("hex", true)->value(), raw)) {
                    request->send(400, "text/plain", "bad hex\n");
                    return;
                }
            } else if (request->hasParam("tnc2", true)) {
                tnc2 = request->getParam("tnc2", true)->value();
            } else {
                request->send(400, "text/plain", "hex or tnc2 required\n");
                return;
            }
            pendingName = name;
            pendingRaw = raw;
            pendingTnc2 = tnc2;
            pending = true;
            request->send(202, "text/plain", "queued\n");
        }
    }

    void setupRoutes(void* serverPointer) {
        logLock = xSemaphoreCreateMutex();
        auto* server = static_cast<AsyncWebServer*>(serverPointer);
        server->on("/lacf/log", HTTP_GET, handleLog);
        server->on("/lacf/tx", HTTP_POST, handleTx);
    }

    void loop() {
        if (!pending) return;
        const String name = pendingName;
        const std::vector<uint8_t> raw = pendingRaw;
        const String tnc2 = pendingTnc2;
        pending = false;
        trace("[LACF-CASE] name=" + name + " free_heap=" + String(ESP.getFreeHeap()) +
              " stack_unused=" + String(LACF::stackUnusedBytes()));
        if (raw.empty()) {
            LoRa_Utils::sendNewPacket(tnc2);
        } else {
            LoRa_Utils::transmitRawForTest(raw.data(), raw.size());
        }
    }
#endif

    void trace(const String& line) {
        Utils::println(line);
#ifdef LACF_RF_TEST
        if (logLock == nullptr) return;
        xSemaphoreTake(logLock, portMAX_DELAY);
        const String stamped = "t=" + String(millis()) + " " + line;
        if (lineCount == LOG_LINES) {
            logBytes -= lines[lineStart].text.length();
            lines[lineStart].text = "";
            lineStart = (lineStart + 1) % LOG_LINES;
            --lineCount;
        }
        const size_t insertAt = (lineStart + lineCount) % LOG_LINES;
        lines[insertAt] = {++sequence, stamped};
        ++lineCount;
        logBytes += stamped.length();
        while (logBytes > LOG_BYTES && lineCount != 0) {
            logBytes -= lines[lineStart].text.length();
            lines[lineStart].text = "";
            lineStart = (lineStart + 1) % LOG_LINES;
            --lineCount;
        }
        xSemaphoreGive(logLock);
#endif
    }
}
