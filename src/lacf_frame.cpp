#include "lacf_frame.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include "hb.h"
#include "set1.h"

#ifdef ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

namespace LACF {

    namespace {
        constexpr int ERR_NOT_STARTED = -100;
        constexpr int ERR_TUPLES = -101;
        bool ready = false;

#ifdef ESP_PLATFORM
        constexpr uint32_t STACK_BYTES = 20480;
        TaskHandle_t worker = nullptr;
        SemaphoreHandle_t requestLock = nullptr;
        SemaphoreHandle_t finished = nullptr;
        const std::function<void()>* job = nullptr;

        void workerLoop(void*) {
            for (;;) {
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
                (*job)();
                xSemaphoreGive(finished);
            }
        }

        void run(const std::function<void()>& work) {
            xSemaphoreTake(requestLock, portMAX_DELAY);
            job = &work;
            xTaskNotifyGive(worker);
            xSemaphoreTake(finished, portMAX_DELAY);
            xSemaphoreGive(requestLock);
        }
#else
        void run(const std::function<void()>& work) { work(); }
#endif

        // Tuples sorted by index; those the mask cannot name are left out.
        bool toReference(const std::vector<NATIVE_APRS::RxtTuple>& tuples, hb_rxt_t& rxt, size_t* dropped) {
            std::vector<NATIVE_APRS::RxtTuple> sorted(tuples);
            std::sort(sorted.begin(), sorted.end(), [](const NATIVE_APRS::RxtTuple& a, const NATIVE_APRS::RxtTuple& b) {
                return a.index < b.index;
            });
            std::memset(&rxt, 0, sizeof rxt);
            size_t skipped = 0;
            for (const auto& tuple : sorted) {
                if (tuple.index > MAX_TUPLE_INDEX) { skipped++; continue; }
                for (int k = 0; k < 4; k++) {
                    if (static_cast<uint8_t>(tuple.tuple[k]) < 33) return false;
                    rxt.t[rxt.n][k] = static_cast<uint8_t>(tuple.tuple[k]) - 33;
                }
                rxt.idx[rxt.n++] = tuple.index;
            }
            if (dropped != nullptr) *dropped = skipped;
            return true;
        }
    }

    bool start() {
        if (ready) return true;
#ifdef ESP_PLATFORM
        requestLock = xSemaphoreCreateMutex();
        finished = xSemaphoreCreateBinary();
        if (requestLock == nullptr || finished == nullptr) return false;
        if (hb_set_list(SET1, SET1_N) != SET1_N) return false;
        if (xTaskCreatePinnedToCore(workerLoop, "lacf", STACK_BYTES, nullptr, 1, &worker, 1) != pdPASS) return false;
#else
        if (hb_set_list(SET1, SET1_N) != SET1_N) return false;
#endif
        ready = true;
        return true;
    }

    bool isFrame(const uint8_t* data, size_t size) {
        return size >= 4 && data[0] == 0x3c && data[1] == 0xff && data[2] == 0x02;
    }

    int decode(const uint8_t* data, size_t size, std::string& tnc2,
               std::vector<NATIVE_APRS::RxtTuple>& tuples, Info* info) {
        tnc2.clear();
        tuples.clear();
        if (!ready) return ERR_NOT_STARTED;
        int result = 0;
        hb_info_t decoded;
        char text[700];
        std::memset(&decoded, 0, sizeof decoded);
        run([&]() { result = hb_decode(data, size, text, sizeof text, &decoded); });
        if (result <= 0) return result == 0 ? HB_ERR_CONTENT : result;
        tnc2.assign(text, static_cast<size_t>(result));
        if (decoded.has_rxt) {
            for (int i = 0; i < decoded.rxt.n; i++) {
                NATIVE_APRS::RxtTuple tuple;
                tuple.index = decoded.rxt.idx[i];
                for (int k = 0; k < 4; k++) tuple.tuple[k] = static_cast<char>(decoded.rxt.t[i][k] + 33);
                tuples.push_back(tuple);
            }
        }
        if (info != nullptr) {
            info->kind = decoded.kind;
            info->cc = decoded.cc;
            info->version = decoded.ver;
            info->payloadLength = decoded.payload_len;
        }
        return result;
    }

    const char* reason(int code) {
        if (code == ERR_NOT_STARTED) return "codec not started";
        if (code == ERR_TUPLES) return "invalid tuple";
        return hb_reason(code);
    }

    bool pathAllowed(const std::string& tnc2) {
        return hb_path_ok(tnc2.data(), tnc2.size()) != 0;
    }

    bool encode(const std::string& tnc2, const std::vector<NATIVE_APRS::RxtTuple>& tuples,
                std::vector<uint8_t>& out, size_t* dropped) {
        out.clear();
        hb_rxt_t rxt;
        if (!ready || !toReference(tuples, rxt, dropped)) return false;
        uint8_t frame[MAX_FRAME];
        size_t size = 0;
        run([&]() { size = hb_encode(tnc2.data(), tnc2.size(), rxt.n ? &rxt : nullptr, frame, sizeof frame, nullptr); });
        if (size == 0) return false;
        out.assign(frame, frame + size);
        return true;
    }

    bool rewrite(const std::vector<uint8_t>& received, const std::string& tnc2,
                 const std::vector<NATIVE_APRS::RxtTuple>& tuples,
                 std::vector<uint8_t>& out, size_t* dropped) {
        out.clear();
        hb_rxt_t rxt;
        if (!ready || !toReference(tuples, rxt, dropped)) return false;
        uint8_t frame[MAX_FRAME];
        size_t size = 0;
        run([&]() {
            size = hb_rewrite(received.data(), received.size(), tnc2.data(), tnc2.size(),
                              rxt.n ? &rxt : nullptr, frame, sizeof frame);
        });
        if (size == 0) return false;
        out.assign(frame, frame + size);
        return true;
    }

    std::string hex(const uint8_t* data, size_t size) {
        static const char digits[] = "0123456789abcdef";
        std::string text;
        text.reserve(size * 2);
        for (size_t i = 0; i < size; i++) {
            text.push_back(digits[data[i] >> 4]);
            text.push_back(digits[data[i] & 15]);
        }
        return text;
    }

    size_t stackUnusedBytes() {
#ifdef ESP_PLATFORM
        if (worker != nullptr) return uxTaskGetStackHighWaterMark(worker);
#endif
        return 0;
    }
}
