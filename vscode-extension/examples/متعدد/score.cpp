// C++: حساب سريع لنقاط المخاطر
#include <string>
#include <vector>
#include "aui.hpp"

static long long risk(const std::vector<long long>& quantities) {
    long long score = 0;
    for (long long q : quantities) score += q > 10 ? q * 7 % 101 : q;
    return score;
}
static std::string label(long long score) { return score > 50 ? "مراجعة" : "آمن"; }
AUI_EXPORT("risk", risk)
AUI_EXPORT("label", label)
