// Every control character must leave as an escape and come back unchanged.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "json_text.h"

int main() {
    std::string mice = "F4MLV-2>TRUWV3:'w27\x1c\x1c\x1c" "aL\"=6}Graywolf", every;
    for (int c = 0; c < 256; c++) if (c != 0) every += static_cast<char>(c < 0x80 ? c : 'x');
    JsonDocument document;
    document[0]["packet"] = mice;
    document[1]["packet"] = every;
    std::string plain, json;
    serializeJson(document, plain);
    JSON_TEXT::serialize(document, json);
    for (char c : json) if (static_cast<unsigned char>(c) < 0x20) { std::fputs("raw control character\n", stderr); return 1; }
    JsonDocument back;
    if (deserializeJson(back, json) || back[0]["packet"] != mice || back[1]["packet"] != every) {
        std::fputs("text changed\n", stderr); return 1;
    }
    JsonDocument clean;
    clean["packet"] = "plain \"text\" \\ \n";
    std::string a, b;
    serializeJson(clean, a); JSON_TEXT::serialize(clean, b);
    if (a != b) { std::fputs("clean output changed\n", stderr); return 1; }
    std::puts(std::getenv("PLAIN") ? plain.c_str() : json.c_str());
}
