#ifndef RECENT_ANSWERS_H_
#define RECENT_ANSWERS_H_

#include <cstdint>
#include <string>

// Answers to the last authenticated commands. A controller that repeats a
// command did not get what it was waiting for: the command is not executed
// again, but its answer is sent once more. Copies of one transmission that
// come through several paths within DUPLICATE_MS get nothing.
class RecentAnswers {
public:
    static constexpr uint32_t DUPLICATE_MS = 25000;

    void remember(uint64_t counter, const std::string& answer, uint32_t nowMs) {
        Entry& entry = entries_[next_];
        entry.counter = counter;
        entry.answer = answer;
        entry.sentMs = nowMs;
        next_ = (next_ + 1) % kEntries;
    }

    // Empty: unknown counter, or a copy of the same transmission.
    std::string repeat(uint64_t counter, uint32_t nowMs) {
        for (Entry& entry : entries_) {
            if (entry.counter != counter || entry.answer.empty()) continue;
            if (nowMs - entry.sentMs < DUPLICATE_MS) return "";
            entry.sentMs = nowMs;
            return entry.answer;
        }
        return "";
    }

private:
    static constexpr unsigned kEntries = 4;
    struct Entry { uint64_t counter = 0; std::string answer; uint32_t sentMs = 0; };
    Entry entries_[kEntries];
    unsigned next_ = 0;
};

#endif
