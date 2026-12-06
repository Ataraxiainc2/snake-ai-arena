#include "common.h"

#include <ctime>
#include <mutex>

#include "crc32.h"

namespace sbr {

std::vector<std::unique_ptr<TacticEntry>> referenceEntries(const Bundle& refs, int copies) {
    static const char* ORDER[] = {"Moonshot_AI-Kimi_K3_High", "Anthropic-Claude_Opus_5.5_IAN",
                                  "Anthropic-Claude_Opus_5.5_NAI", "Skeleton"};
    std::vector<std::unique_ptr<TacticEntry>> all = refs.entries("ref-", true);
    std::vector<std::unique_ptr<TacticEntry>> out;
    for (int k = 1; k <= copies; k++) {
        for (const char* name : ORDER) {
            for (auto& e : all) {
                if (e->name != std::string("ref-") + name) continue;
                auto c = std::make_unique<TacticEntry>(*e);
                if (k > 1) c->name += "#" + std::to_string(k);
                out.push_back(std::move(c));
            }
        }
    }
    return out;
}

std::string digest(const Arena& a) {
    Crc32 crc;
    int best = 0;
    for (auto& sp : a.snakes) {
        const Snake& s = *sp;
        crc.putInt(s.id);
        crc.putInt(s.alive ? 1 : 0);
        crc.putInt(s.score);
        crc.putInt(s.body.size());
        for (int k = 0; k < s.body.size(); k++) crc.putInt(s.body[k]);
        best = std::max(best, s.bestScore());
    }
    for (int f : a.foods) crc.putInt(f);
    char buf[64];
    std::snprintf(buf, sizeof buf, "crc %08x best %d", crc.value(), best);
    return buf;
}

std::string localTime() {
    static std::mutex m;
    std::lock_guard<std::mutex> l(m);
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buf;
}

}  // namespace sbr
