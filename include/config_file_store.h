#ifndef CONFIG_FILE_STORE_H_
#define CONFIG_FILE_STORE_H_

#include <cstddef>
#include <cstdint>

// Replaces the configuration file without ever leaving a truncated one: the
// new content is written beside it and checked, then takes its name. A power
// cut at any point leaves either the previous or the new complete file, which
// recover() puts back in place at boot. FS is SPIFFS, or a simulation in the
// host test.
namespace CONFIG_FILE {

constexpr const char* kPath = "/igate_conf.json";
constexpr const char* kNew  = "/igate_conf.new";
constexpr const char* kOld  = "/igate_conf.old";
// Kept by the laboratory restore page; may be much older than the others.
constexpr const char* kLaboratory = "/igate_conf.ota-previous";

// At boot, before the file is read.
template <class FS> void recover(FS& fs) {
    if (!fs.exists(kPath)) {
        // Cut between the two renames of commit(): kNew is complete there.
        if (fs.exists(kNew)) fs.rename(kNew, kPath);
        else if (fs.exists(kOld)) fs.rename(kOld, kPath);
        else if (fs.exists(kLaboratory)) fs.rename(kLaboratory, kPath);
    }
    if (!fs.exists(kPath)) return;
    if (fs.exists(kNew)) fs.remove(kNew);   // cut while it was being written
    if (fs.exists(kOld)) fs.remove(kOld);
}

// Gives the complete content of kNew its final name.
template <class FS> bool commit(FS& fs) {
    if (fs.exists(kOld) && !fs.remove(kOld)) return false;
    if (fs.exists(kPath) && !fs.rename(kPath, kOld)) return false;
    if (!fs.rename(kNew, kPath)) {
        fs.rename(kOld, kPath);
        return false;
    }
    fs.remove(kOld);
    return true;
}

template <class FS> bool sizeIs(FS& fs, const char* path, size_t size) {
    auto file = fs.open(path, "r");
    if (!file) return false;
    const bool same = file.size() == size;
    file.close();
    return same;
}

// write(file) returns the number of bytes written; expected is what a complete
// file holds. On failure the configuration in place is untouched.
template <class FS, class Write> bool replace(FS& fs, size_t expected, Write write) {
    auto file = fs.open(kNew, "w");
    if (!file) return false;
    const size_t written = write(file);
    file.close();
    if (expected == 0 || written != expected || !sizeIs(fs, kNew, expected)) {
        fs.remove(kNew);
        return false;
    }
    return commit(fs);
}

template <class In, class Out> size_t copyContent(In& in, Out& out) {
    uint8_t buffer[256];
    size_t total = 0, n;
    while ((n = in.read(buffer, sizeof buffer)) > 0) {
        if (out.write(buffer, n) != n) return 0;
        total += n;
    }
    return total;
}

// Puts a saved copy back as the configuration.
template <class FS> bool restore(FS& fs, const char* from) {
    auto in = fs.open(from, "r");
    if (!in) return false;
    const size_t size = in.size();
    const bool ok = replace(fs, size, [&](decltype(in)& out) { return copyContent(in, out); });
    in.close();
    return ok;
}

// Keeps a copy of the configuration.
template <class FS> bool keepCopy(FS& fs, const char* to) {
    auto in = fs.open(kPath, "r");
    if (!in) return false;
    const size_t size = in.size();
    auto out = fs.open(to, "w");
    if (!out) { in.close(); return false; }
    const size_t copied = copyContent(in, out);
    in.close();
    out.close();
    if (size != 0 && copied == size && sizeIs(fs, to, size)) return true;
    fs.remove(to);
    return false;
}

} // namespace CONFIG_FILE

#endif
