#pragma once

#include "../types/SMTtypes.h"
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

class BitBlaster {
private:
    struct BitVal {
        bool isConst = false;
        bool cVal = false; // érvényes, ha isConst == true
        int lit = 0;       // érvényes, ha isConst == false (a newVar() által adott sorszám vagy annak negáltja)
    };

    using ASTNode = std::variant<BVLeaf, UnaryOp, BinaryOp, PlaceHolder>;

    int numVars = 0;
    int numClauses = 0;
    std::string clausesBuf;
    std::vector<std::vector<BitVal>> memo;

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

    // --- Vektoros logikai műveletek ---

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

    // --- Alap összehasonlító műveletek (1 bites std::vector<BitVal> eredménnyel) ---

    // (= a b)
    std::vector<BitVal> bvEq(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        BitVal acc = {true, true, 0};
        for (size_t i = 0; i < a.size(); ++i) {
            BitVal diff = gateXor(a[i], b[i]);
            BitVal eqBit = diff.isConst
                ? BitVal{true, !diff.cVal, 0}
                : BitVal{false, false, -diff.lit};
            acc = gateAnd(acc, eqBit);
        }
        return {acc};
    }

    // (bvult a b) : előjel nélküli a < b (LSB -> MSB)
    std::vector<BitVal> bvUlt(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        BitVal lt = {true, false, 0};
        for (size_t i = 0; i < a.size(); ++i) {
            BitVal notA = a[i].isConst
                ? BitVal{true, !a[i].cVal, 0}
                : BitVal{false, false, -a[i].lit};

            BitVal diff = gateXor(a[i], b[i]);
            BitVal eqBit = diff.isConst
                ? BitVal{true, !diff.cVal, 0}
                : BitVal{false, false, -diff.lit};

            BitVal bitLt = gateAnd(notA, b[i]);
            lt = gateOr(bitLt, gateAnd(eqBit, lt));
        }
        return {lt};
    }

    // --- Származtatott összehasonlító műveletek az SMT-LIB szabvány szerint ---

    // (bvule a b) := (or (bvult a b) (= a b))
    std::vector<BitVal> bvUle(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        return {gateOr(bvUlt(a, b)[0], bvEq(a, b)[0])};
    }

    // (bvugt a b) := (bvult b a)
    std::vector<BitVal> bvUgt(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        return bvUlt(b, a);
    }

    // (bvuge a b) := (or (bvult b a) (= a b))
    std::vector<BitVal> bvUge(const std::vector<BitVal>& a, const std::vector<BitVal>& b) {
        return {gateOr(bvUlt(b, a)[0], bvEq(a, b)[0])};
    }

    // --- Művelet-kiértékelők ---

    std::vector<BitVal> evalUnary(std::string_view rel, const std::vector<BitVal>& child) {
        if (rel == "bvnot") return bvNot(child);
        throw std::runtime_error("Nem tamogatott egyoperandusu muvelet: " + std::string(rel));
    }

    std::vector<BitVal> evalBinary(std::string_view rel, const std::vector<BitVal>& lhs, const std::vector<BitVal>& rhs) {
        if (rel == "bvor")  return bvOr(lhs, rhs);
        if (rel == "bvand") return bvAnd(lhs, rhs);
        if (rel == "bvxor") return bvXor(lhs, rhs);
        if (rel == "=")     return bvEq(lhs, rhs);
        if (rel == "bvult") return bvUlt(lhs, rhs);
        if (rel == "bvule") return bvUle(lhs, rhs);
        if (rel == "bvugt") return bvUgt(lhs, rhs);
        if (rel == "bvuge") return bvUge(lhs, rhs);
        throw std::runtime_error("Nem tamogatott ketoperandusu muvelet: " + std::string(rel));
    }

    void assertBit(BitVal cond) {
        if (cond.isConst) {
            if (!cond.cVal) {
                addClause({});
            }
            return;
        }
        addClause({cond.lit});
    }
    //--- eval variants ---

std::vector<BitVal> evalNode(const BVLeaf& node) {
        return leafToBits(node);
    }

    std::vector<BitVal> evalNode(const PlaceHolder&) {
        return {};
    }

    std::vector<BitVal> evalNode(const UnaryOp& node) {
        return evalUnary(node.relation, memo[static_cast<size_t>(node.child)]);
    }

    std::vector<BitVal> evalNode(const BinaryOp& node) {
        return evalBinary(
            node.relation,
            memo[static_cast<size_t>(node.child1)],
            memo[static_cast<size_t>(node.child2)]
        );
    }

public:
    std::string run(const std::vector<ASTNode>& ast, const std::vector<int>& assertRoots) {
        numVars = 0;
        numClauses = 0;
        clausesBuf.clear();
        memo.assign(ast.size(), {});

        for (size_t idx = assertRoots[0]; idx-- > 0; ) {

            memo[idx] = std::visit([this](const auto& node) { return evalNode(node); }, ast[idx]);
        }
        for (size_t idx = ast.size(); idx-- > assertRoots[0]; ) {

            memo[idx] = std::visit([this](const auto& node) { return evalNode(node); }, ast[idx]);
        }

        for (int rootIdx : assertRoots) {

            assertBit(memo[static_cast<size_t>(rootIdx)][0]);
        }

        std::string header = "p cnf " + std::to_string(numVars) + " " + std::to_string(numClauses) + "\n";
        return header + clausesBuf;
    }
};