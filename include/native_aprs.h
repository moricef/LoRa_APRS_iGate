#ifndef NATIVE_APRS_H_
#define NATIVE_APRS_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Native LoRa APRS frame, draft 0 (docs/LORA_APRS_NATIVE_FORMAT.md).
// encode() and decode() round-trip a TNC2 packet byte for byte; anything
// the draft cannot represent exactly is carried as raw text. Strings hold
// raw bytes (one char per byte).
namespace NATIVE_APRS {

    // RXT measurement attached to path element `index`: RSSI SNR FO TTH,
    // each one character in '!'..'z' as in the text trailer.
    struct RxtTuple {
        uint8_t index;
        char    tuple[4];
    };

    // Snapshot kept with the RF reception, including while a relay is queued.
    // The path indexes remain authoritative; text fingerprints are only an
    // export representation, never used to recover these owners.
    struct RxtState {
        bool native = false;
        std::string packet;
        std::vector<RxtTuple> tuples;
        bool relayOnly = false;           // LACF header only, never export as APRS
        std::vector<uint8_t> lacfFrame;   // received LACF frame, copied when relayed
    };

    // Index of each tuple in usedPathNodes(), or -1 for an unused/alias entry.
    std::vector<int> tupleOwners(const std::string& packet,
                                const std::vector<RxtTuple>& tuples,
                                const std::string& regionalAliases = "");
    // Printable export for logs; supports all eight native measurements.
    // It does not preserve positional identity and must not be decoded back.
    std::string rawTuples(const std::string& packet, const std::vector<RxtTuple>& tuples);
    // Same source, destination and information, irrespective of transport path.
    bool samePacketContent(const std::string& first, const std::string& second);

    // Move measurements to their full callsign in a rewritten relay path.
    // Removed relays lose their measurement. Repeated callsigns must retain
    // their occurrence count, otherwise their identity cannot be recovered.
    // False also prevents accidentally attaching a snapshot to another packet.
    bool remapRxt(const RxtState& state, const std::string& packet,
                  const std::string& regionalAliases, std::vector<RxtTuple>& tuples);
    bool appendRelayTuple(const std::string& packet, const std::string& callsign,
                          const std::string& values, const std::string& regionalAliases,
                          std::vector<RxtTuple>& tuples);

    // Header byte: path count (bits 7-4), RXT block (bit 3),
    // Huffman text (bit 2), information kind (bits 1-0).
    constexpr uint8_t RXT_FLAG     = 0x08;
    constexpr uint8_t TEXT_HUFFMAN = 0x04;
    constexpr uint8_t KIND_MASK    = 0x03;
    constexpr uint8_t KIND_RAW      = 0;
    constexpr uint8_t KIND_POSITION = 1;

    constexpr size_t PREFIX_BYTES = 3;          // '<' 0xFF 0x02
    constexpr size_t MAX_PATH     = 15;
    constexpr size_t MAX_RXT      = 8;          // path elements a tuple can refer to

    // False when the packet cannot be encoded (no ':' or '>', path longer
    // than MAX_PATH, raw address element longer than 31 bytes, invalid tuple).
    bool encode(const std::string& tnc2, const std::vector<RxtTuple>& rxt,
                std::vector<uint8_t>& out);

    // False on a malformed frame. rxt is returned in path order.
    bool decode(const uint8_t* data, size_t size, std::string& tnc2,
                std::vector<RxtTuple>& rxt);

    bool isNativeFrame(const uint8_t* data, size_t size);

    // Text packet for the existing RXT v2 pipeline: tnc2 plus a v2 trailer
    // built from rxt (fingerprint of the path element, then the 4 characters).
    // The trailer is left out when there are more than RXT_Protocol::MAX_TUPLES
    // tuples or when it would not pass RXT_Protocol::trailerMatchesPath().
    std::string toText(const std::string& tnc2, const std::vector<RxtTuple>& rxt,
                       const std::string& regionalAliases = "");

    // Inverse of toText(): split a text packet into tnc2 and its RXT tuples,
    // each placed on the path element whose fingerprint it carries (in path
    // order). A trailer that fails RXT_Protocol::trailerMatchesPath() is not
    // RXT and stays in tnc2. Returns false if a tuple matches no element, or
    // if several relays of the path can have produced it.
    bool fromText(const std::string& text, const std::string& regionalAliases,
                  std::string& tnc2, std::vector<RxtTuple>& rxt);

    // Free text the encoder carries (position comment without /A=, or the
    // whole information field). Used to build the Huffman table.
    std::string freeText(const std::string& tnc2);

    // Canonical Huffman over bytes with the fixed table.
    std::vector<uint8_t> huffmanEncode(const std::string& text);
    bool huffmanDecode(const uint8_t* data, size_t size, size_t count, std::string& text);

}

#endif
