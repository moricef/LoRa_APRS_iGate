// Configuration file replacement cut at every step, answers to repeated
// commands, and the pause between an ACK and its answer.
#include "config_file_store.h"
#include "recent_answers.h"
#include "reply_pause.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

struct PowerCut {};

// Flash whose power fails before its nth change; a write keeps half its bytes.
struct Flash {
    std::map<std::string, std::string> files;
    int cutAt = 0, step = 0;
    size_t room = 100000;
    bool renameFails = false;
    struct File {
        Flash* flash = nullptr;
        std::string name, data;
        size_t at = 0;
        bool writing = false;
        explicit operator bool() const { return flash != nullptr; }
        size_t size() const { return flash->files.at(name).size(); }
        size_t read(uint8_t* out, size_t n) {
            n = std::min(n, data.size() - at);
            memcpy(out, data.data() + at, n);
            at += n;
            return n;
        }
        size_t write(const uint8_t* in, size_t n) {
            std::string& file = flash->files[name];
            if (flash->change()) { file.append(reinterpret_cast<const char*>(in), n / 2); throw PowerCut(); }
            n = std::min(n, flash->room - std::min(flash->room, file.size()));
            file.append(reinterpret_cast<const char*>(in), n);
            return n;
        }
        void close() {}
    };
    bool change() { return ++step == cutAt; }
    bool exists(const char* p) { return files.count(p) != 0; }
    File open(const char* p, const char* mode) {
        File f;
        if (*mode == 'w') {
            if (change()) throw PowerCut();
            files[p] = "";
        } else if (!exists(p)) return f;
        f.flash = this; f.name = p; f.data = files[p];
        return f;
    }
    bool remove(const char* p) { if (change()) throw PowerCut(); return files.erase(p) != 0; }
    bool rename(const char* from, const char* to) {
        if (change()) throw PowerCut();
        if (renameFails || !exists(from) || exists(to)) return false; // as SPIFFS
        files[to] = files[from]; files.erase(from);
        return true;
    }
};

static bool store(Flash& flash, const std::string& text) {
    return CONFIG_FILE::replace(flash, text.size(), [&](Flash::File& f) {
        size_t done = 0;
        while (done < text.size()) {
            const size_t n = f.write(reinterpret_cast<const uint8_t*>(text.data()) + done, std::min<size_t>(300, text.size() - done));
            if (n == 0) break;
            done += n;
        }
        return done;
    });
}

int main() {
    const std::string before(900, 'a'), after(1300, 'b');
    int cuts = 0;
    for (int kind = 0; kind < 2; ++kind) {              // a save, or the rollback of a radio change
        for (int cut = 1;; ++cut) {
            Flash flash;
            flash.files[CONFIG_FILE::kPath] = before;
            flash.files["/prev"] = after;
            flash.files[CONFIG_FILE::kLaboratory] = "very old"; // never preferred
            flash.cutAt = cut;
            bool finished = false;
            try { finished = kind ? CONFIG_FILE::restore(flash, "/prev") : store(flash, after); } catch (PowerCut&) { ++cuts; }
            const bool wasCut = flash.step >= cut;
            // The next boot may be cut as well, at any step.
            for (int again = 1; again < 6; ++again) {
                Flash boot = flash;
                boot.cutAt = again; boot.step = 0;
                try { CONFIG_FILE::recover(boot); } catch (PowerCut&) {}
                boot.cutAt = 0;
                CONFIG_FILE::recover(boot);
                const std::string got = boot.files.at(CONFIG_FILE::kPath);
                assert(got == before || got == after);
                assert(!boot.exists(CONFIG_FILE::kNew) && !boot.exists(CONFIG_FILE::kOld));
                if (!wasCut) assert(finished && got == after);
            }
            if (!wasCut) break;
        }
    }
    assert(cuts > 10);

    Flash laboratory;                                   // cut in the laboratory restore page
    laboratory.files[CONFIG_FILE::kLaboratory] = before;
    CONFIG_FILE::recover(laboratory);
    assert(laboratory.files.at(CONFIG_FILE::kPath) == before);

    Flash full;                                         // no room: the old file stays
    full.files[CONFIG_FILE::kPath] = before;
    full.room = 500;
    assert(!store(full, after) && full.files.at(CONFIG_FILE::kPath) == before && !full.exists(CONFIG_FILE::kNew));
    assert(!CONFIG_FILE::keepCopy(full, "/prev") && !full.exists("/prev"));
    Flash stuck;
    stuck.files[CONFIG_FILE::kPath] = before;
    stuck.renameFails = true;
    assert(!store(stuck, after) && stuck.files.at(CONFIG_FILE::kPath) == before);
    Flash fresh;                                        // first start: no file yet
    assert(store(fresh, after) && fresh.files.at(CONFIG_FILE::kPath) == after);
    assert(!CONFIG_FILE::restore(fresh, "/missing") && fresh.files.at(CONFIG_FILE::kPath) == after);
    assert(CONFIG_FILE::keepCopy(fresh, "/prev") && fresh.files.at("/prev") == after);

    RecentAnswers answers;
    answers.remember(7, "TX=ON", 1000);
    assert(answers.repeat(7, 4000).empty());            // copy through another path
    assert(answers.repeat(7, 26000) == "TX=ON");        // repeated by the controller
    assert(answers.repeat(7, 27000).empty());           // copy of that repetition
    assert(answers.repeat(7, 51000) == "TX=ON");
    assert(answers.repeat(8, 51000).empty());
    for (uint64_t n = 8; n < 12; ++n) answers.remember(n, "x", 51000);
    assert(answers.repeat(7, 90000).empty() && answers.repeat(11, 90000) == "x");
    RecentAnswers wrap;
    wrap.remember(1, "y", UINT32_MAX - 999);
    assert(wrap.repeat(1, 20000).empty() && wrap.repeat(1, 24000) == "y");

    assert(REPLY_PAUSE::afterAck("PINAL>APLRG1", 2100) == 0);
    assert(REPLY_PAUSE::afterAck("PINAL>APLRG1,SOMTNP", 2100) == 3600);
    assert(REPLY_PAUSE::afterAck("PINAL>APLRG1,A,B", 2100) == 7200);
    assert(REPLY_PAUSE::afterAck("PINAL>APLRG1,A,B,C", 2100) == 7200);
    std::printf("exchange tests passed, %d power cuts\n", cuts);
}
