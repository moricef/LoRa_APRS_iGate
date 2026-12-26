#ifndef JSON_TEXT_H_
#define JSON_TEXT_H_

#include <ArduinoJson.h>

// ArduinoJson 7.4.3 writes most control characters unescaped, which RFC 8259
// forbids: one Mic-E packet then makes a browser refuse the whole document.
namespace JSON_TEXT {

    // Compact output has no control character outside its strings.
    template <typename Text>
    void escapeControls(Text& json) {
        size_t controls = 0;
        for (size_t i = 0; i < json.length(); i++) controls += static_cast<uint8_t>(json[i]) < 0x20;
        if (controls == 0) return;
        Text escaped;
        escaped.reserve(json.length() + 5 * controls);
        for (size_t i = 0; i < json.length(); i++) {
            const uint8_t c = static_cast<uint8_t>(json[i]);
            if (c < 0x20) {
                escaped += "\\u00";
                escaped += c < 0x10 ? '0' : '1';
                escaped += "0123456789abcdef"[c & 15];
            } else {
                escaped += json[i];
            }
        }
        json = escaped;
    }

    template <typename Document, typename Text>
    void serialize(const Document& document, Text& json) {
        serializeJson(document, json);
        escapeControls(json);
    }
}

#endif
