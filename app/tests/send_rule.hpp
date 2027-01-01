// SPDX-License-Identifier: GPL-3.0-only
// For stand-ins of most::Client: what the real one (src/most/client.cpp) lets a program send. A stand-in that took everything
// hid for a long time that the cluster's arrival time was never sent.
#ifndef SEND_RULE_HPP
#define SEND_RULE_HPP
#include "most/client.hpp"
#include <vector>
struct SendRule {
    struct Exact { unsigned fblock, inst, fkt, op, lo, hi; };
    std::vector<unsigned> blocks; std::vector<Exact> exact;
    bool block(unsigned fb, unsigned inst) {
        if (blocks.size() >= (size_t)nbt::most::Client::kMaxSendKeys) return false;
        blocks.push_back(fb << 8 | inst); return true;
    }
    bool one(unsigned fb, unsigned inst, unsigned fkt, unsigned op, unsigned lo, unsigned hi) {
        if (exact.size() >= (size_t)nbt::most::Client::kMaxExact || lo < 0x0100 || hi == 0xFFFF || lo > hi) return false;
        const Exact e = { fb, inst, fkt, op, lo, hi };
        exact.push_back(e); return true;
    }
    bool lets(const nbt::most::Msg& m) const {
        for (size_t i = 0; i < blocks.size(); ++i)
            if (blocks[i] == ((unsigned)m.fblock << 8 | m.inst) && m.opType <= nbt::most::kOpStartAck && m.dst >= 0x0100 && m.dst <= 0x0FFF) return true;
        for (size_t i = 0; i < exact.size(); ++i) {
            const Exact& e = exact[i];
            if (e.fblock == m.fblock && e.inst == m.inst && e.fkt == m.fkt && e.op == m.opType && m.dst >= e.lo && m.dst <= e.hi) return true;
        }
        return false;
    }
};
#endif
