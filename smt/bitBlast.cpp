#pragma once

#include "../types/SMTtypes.h"
#include <initializer_list>
#include <string>
#include <vector>

class BitBlaster {
private:
    struct BitVal {
        bool isConst = false;
        bool cVal = false; // érvényes, ha isConst == true
        int lit = 0;       // érvényes, ha isConst == false (a newVar() által adott sorszám vagy annak negáltja)
    };

    int numVars = 0;
    int numClauses = 0;
    std::string clausesBuf;

    int newVar() {
        return ++numVars;
    }

    void addClause(std::initializer_list<int> lits) {
        for (int lit : lits) {
            clausesBuf += std::to_string(lit);
            clausesBuf += ' ';
        }
        clausesBuf += "0\n";
        ++numClauses;
    }

    // --- GATEK ---

    BitVal gateAnd(BitVal a, BitVal b) {
        if ((a.isConst && !a.cVal) || (b.isConst && !b.cVal)) {
            return {true, false, 0};
        }
        if (a.isConst && a.cVal) return b;
        if (b.isConst && b.cVal) return a;

        int out = newVar();
        addClause({a.lit, -out});
        addClause({b.lit, -out});
        addClause({-a.lit, -b.lit, out});
        return {false, false, out};
    }

    BitVal gateOr(BitVal a, BitVal b) {
        if ((a.isConst && a.cVal) || (b.isConst && b.cVal)) {
            return {true, true, 0};
        }
        if (a.isConst && !a.cVal) return b;
        if (b.isConst && !b.cVal) return a;

        int out = newVar();
        addClause({-a.lit, out});
        addClause({-b.lit, out});
        addClause({a.lit, b.lit, -out});
        return {false, false, out};
    }

    BitVal gateXor(BitVal a, BitVal b) {
        if (a.isConst && b.isConst) {
            return {true, a.cVal != b.cVal, 0};
        }
        if (a.isConst) {
            return {false, false, a.cVal ? -b.lit : b.lit};
        }
        if (b.isConst) {
            return {false, false, b.cVal ? -a.lit : a.lit};
        }

        int out = newVar();
        addClause({-a.lit, -b.lit, -out});
        addClause({a.lit, b.lit, -out});
        addClause({-a.lit, b.lit, out});
        addClause({a.lit, -b.lit, out});
        return {false, false, out};
    }

    // --- Segédfüggvény: BVLeaf -> bitenkénti BitVal vektor ---

    std::vector<BitVal> leafToBits(const BVLeaf& leaf) {
        std::vector<BitVal> bits;
        bits.reserve(leaf.type.size());

        size_t cIdx = 0;
        for (size_t i = 0; i < leaf.type.size(); ++i) {
            if (!leaf.type[i]) {
                bits.push_back({true, leaf.constats[cIdx], 0});
                ++cIdx;
            } else {
                bits.push_back({false, false, newVar()});
            }
        }
        return bits;
    }

    // --- Vektoros műveletek ---

    std::vector<BitVal> bvNot(const std::vector<BitVal>& a) {
        std::vector<BitVal> res;
        res.reserve(a.size());
        for (const BitVal& bit : a) {
            if (bit.isConst) {
                res.push_back({true, !bit.cVal, 0});
            } else {
                res.push_back({false, false, -bit.lit});
            }
        }
        return res;
    }

    std::vector<BitVal> bvAnd(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        std::vector<BitVal> res;
        res.reserve(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            res.push_back(gateAnd(a[i], b[i]));
        }
        return res;
    }

    std::vector<BitVal> bvOr(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        std::vector<BitVal> res;
        res.reserve(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            res.push_back(gateOr(a[i], b[i]));
        }
        return res;
    }

    std::vector<BitVal> bvXor(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        std::vector<BitVal> res;
        res.reserve(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            res.push_back(gateXor(a[i], b[i]));
        }
        return res;
    }
};